#include "assistanttext.h"

#include <QRegularExpression>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace {

const QStringList kMonths = {"janvier", "fevrier", "mars",      "avril",   "mai",      "juin",
                             "juillet", "aout",    "septembre", "octobre", "novembre", "decembre"};
const QStringList kWeekdays = {"lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi", "dimanche"};

// Comme normalize(), mais en gardant les séparateurs des dates et des heures.
QString simplifyKeeping(const QString &text, const QString &kept)
{
    const QString decomposed = text.toLower().normalized(QString::NormalizationForm_D);
    QString result;
    for (const QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing) {
            continue;
        }
        result += c.isLetterOrNumber() || kept.contains(c) ? c : QChar(' ');
    }
    return result.simplified();
}

QRegularExpressionMatch match(const QString &pattern, const QString &text)
{
    return QRegularExpression(pattern).match(text);
}

// Jour et mois (année facultative) écrits en chiffres ou avec le nom du mois ; year vaut 0 si absente.
bool readDayMonth(const QString &s, int &day, int &month, int &year)
{
    QRegularExpressionMatch m = match("\\b(\\d{4})-(\\d{2})-(\\d{2})\\b", s);
    if (m.hasMatch()) {
        year = m.captured(1).toInt();
        month = m.captured(2).toInt();
        day = m.captured(3).toInt();
        return true;
    }
    m = match("\\b(\\d{1,2})[/.\\-](\\d{1,2})(?:[/.\\-](\\d{4}|\\d{2}))?\\b", s);
    if (m.hasMatch()) {
        day = m.captured(1).toInt();
        month = m.captured(2).toInt();
        year = m.captured(3).toInt();
        if (year > 0 && year < 100) {
            year += year > 30 ? 1900 : 2000;
        }
        return true;
    }
    m = match("\\b(\\d{1,2}|1er)\\s+(" + kMonths.join('|') + ")(?:\\s+(\\d{4}))?\\b", s);
    if (m.hasMatch()) {
        day = m.captured(1) == "1er" ? 1 : m.captured(1).toInt();
        month = kMonths.indexOf(m.captured(2)) + 1;
        year = m.captured(3).toInt();
        return true;
    }
    return false;
}

int editDistance(const QString &a, const QString &b)
{
    QVector<int> previous(b.size() + 1);
    QVector<int> current(b.size() + 1);
    for (int j = 0; j <= b.size(); ++j) {
        previous[j] = j;
    }
    for (int i = 1; i <= a.size(); ++i) {
        current[0] = i;
        for (int j = 1; j <= b.size(); ++j) {
            const int substitution = previous[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            current[j] = std::min({previous[j] + 1, current[j - 1] + 1, substitution});
        }
        previous = current;
    }
    return previous[b.size()];
}

// 0 : tous les mots identiques ; 1 : ressemblants ; -1 : ne correspond pas.
int matchQuality(const QString &query, const QString &name)
{
    QStringList wanted = AssistantText::normalize(query).split(' ', Qt::SkipEmptyParts);
    for (const QString &title : {QString("m"), QString("mr"), QString("mme"), QString("monsieur"),
                                 QString("madame"), QString("mademoiselle"), QString("patient"),
                                 QString("patiente")}) {
        wanted.removeAll(title);
    }
    if (wanted.isEmpty()) {
        return -1;
    }

    QStringList available = AssistantText::normalize(name).split(' ', Qt::SkipEmptyParts);
    int quality = 0;
    for (const QString &word : wanted) {
        int best = -1;
        int bestDistance = 99;
        for (int i = 0; i < available.size(); ++i) {
            const int distance = editDistance(word, available[i]);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = i;
            }
        }
        const int tolerated = word.size() >= 7 ? 2 : word.size() >= 4 ? 1 : 0;
        if (best < 0 || bestDistance > tolerated) {
            return -1;
        }
        if (bestDistance > 0) {
            quality = 1;
        }
        available.removeAt(best);
    }
    return quality;
}

}

namespace AssistantText {

QString normalize(const QString &text)
{
    return simplifyKeeping(text, QString());
}

QDate parseDate(const QString &text, const QDate &today)
{
    const QString s = simplifyKeeping(text, "/.-");
    if (s.isEmpty()) {
        return QDate();
    }
    const QString words = normalize(text);

    if (words.contains("apres demain")) {
        return today.addDays(2);
    }
    if (words.contains(QRegularExpression("\\bdemain\\b"))) {
        return today.addDays(1);
    }
    if (words.contains("aujourd hui") || words.contains("aujourdhui") || words == "ce jour" ||
        words.contains("ce matin") || words.contains("ce soir") || words.contains("cet apres midi")) {
        return today;
    }
    if (words.contains(QRegularExpression("\\bhier\\b"))) {
        return today.addDays(-1);
    }

    int day = 0;
    int month = 0;
    int year = 0;
    if (readDayMonth(s, day, month, year)) {
        if (year > 0) {
            return QDate(year, month, day);
        }
        const QDate thisYear(today.year(), month, day);
        return thisYear.isValid() && thisYear < today ? thisYear.addYears(1) : thisYear;
    }

    QRegularExpressionMatch m = match("\\bdans (\\d+) (jour|jours|semaine|semaines|mois)\\b", words);
    if (m.hasMatch()) {
        const int count = m.captured(1).toInt();
        if (m.captured(2).startsWith("jour")) {
            return today.addDays(count);
        }
        return m.captured(2) == "mois" ? today.addMonths(count) : today.addDays(7 * count);
    }

    for (int i = 0; i < kWeekdays.size(); ++i) {
        if (words.contains(QRegularExpression("\\b" + kWeekdays[i] + "\\b"))) {
            // Le prochain jour de ce nom, jamais aujourd'hui.
            const int ahead = (i + 1 - today.dayOfWeek() + 7) % 7;
            return today.addDays(ahead == 0 ? 7 : ahead);
        }
    }

    // « le 12 » : le prochain 12 du mois.
    m = match("^(?:le )?(\\d{1,2})$", words);
    if (m.hasMatch()) {
        QDate date(today.year(), today.month(), m.captured(1).toInt());
        return date.isValid() && date < today ? date.addMonths(1) : date;
    }
    return QDate();
}

QDate parseBirthDate(const QString &text, const QDate &today)
{
    int day = 0;
    int month = 0;
    int year = 0;
    if (!readDayMonth(simplifyKeeping(text, "/.-"), day, month, year) || year <= 0) {
        return QDate();
    }
    const QDate date(year, month, day);
    return date.isValid() && date <= today && year >= 1900 ? date : QDate();
}

QTime parseTime(const QString &text)
{
    const QString s = simplifyKeeping(text, ":");

    int hour = -1;
    int minute = 0;
    QRegularExpressionMatch m = match("\\b(\\d{1,2})\\s*(?:h|:|heures?)\\s*(\\d{2})?(?![a-z0-9])", s);
    if (m.hasMatch()) {
        hour = m.captured(1).toInt();
        minute = m.captured(2).toInt();
    } else if (s.contains(QRegularExpression("\\bmidi\\b")) && !s.contains("apres midi")) {
        hour = 12;
    } else {
        m = match("^(?:a )?(\\d{1,2})$", s);
        if (!m.hasMatch()) {
            return QTime();
        }
        hour = m.captured(1).toInt();
    }

    if (minute == 0) {
        if (s.contains("et demi")) {
            minute = 30;
        } else if (s.contains("et quart")) {
            minute = 15;
        }
    }
    // « 3 heures de l'après-midi » : 15 h.
    if (hour < 12 && (s.contains("apres midi") || s.contains("du soir"))) {
        hour += 12;
    }
    return QTime(hour, minute); // invalide si hors bornes
}

QString parseSex(const QString &text)
{
    const QString s = normalize(text);
    if (s.contains(QRegularExpression("\\b(f|femme|feminin|feminine|fille|madame)\\b"))) {
        return "F";
    }
    if (s.contains(QRegularExpression("\\b(m|homme|masculin|garcon|monsieur)\\b"))) {
        return "M";
    }
    return QString();
}

bool isYes(const QString &text)
{
    static const QStringList answers = {"oui",       "ok",       "okay",        "d accord",    "confirme",
                                        "confirmer", "je confirme", "valide",   "valider",     "vas y",
                                        "c est bon", "oui confirme", "oui vas y", "parfait",   "exact"};
    return answers.contains(normalize(text));
}

bool isNo(const QString &text)
{
    static const QStringList answers = {"non",          "annule",   "annuler", "stop",  "laisse tomber",
                                        "non annule",   "non merci", "abandonne", "rien", "pas maintenant"};
    return answers.contains(normalize(text));
}

int parseChoice(const QString &text, int count)
{
    QString s = normalize(text);
    s.remove(QRegularExpression("^(le |la |numero |n )+"));

    static const QStringList ordinals = {"premier", "deuxieme", "troisieme", "quatrieme", "cinquieme", "sixieme"};
    int index = ordinals.indexOf(s);
    if (index < 0 && s == "premiere") {
        index = 0;
    }
    if (index < 0 && (s == "second" || s == "seconde")) {
        index = 1;
    }
    if (index < 0) {
        bool ok = false;
        const int number = s.toInt(&ok);
        index = ok ? number - 1 : -1;
    }
    return index >= 0 && index < count ? index : -1;
}

QString properName(const QString &name)
{
    QString result = name.simplified();
    if (result != result.toLower() && result != result.toUpper()) {
        return result;
    }
    result = result.toLower();
    for (int i = 0; i < result.size(); ++i) {
        if (i == 0 || result[i - 1] == ' ' || result[i - 1] == '-' || result[i - 1] == '\'') {
            result[i] = result[i].toUpper();
        }
    }
    return result;
}

PatientMatch findPatients(const QString &query, const QList<PatientRecord> &patients)
{
    PatientMatch exact;
    PatientMatch close;
    exact.exact = true;
    for (const PatientRecord &patient : patients) {
        const int quality = matchQuality(query, patient.firstName + " " + patient.lastName);
        if (quality == 0) {
            exact.patients.append(patient);
        } else if (quality == 1) {
            close.patients.append(patient);
        }
    }
    return exact.patients.isEmpty() ? close : exact;
}

bool nameMatches(const QString &query, const QString &name)
{
    return matchQuality(query, name) >= 0;
}

}
