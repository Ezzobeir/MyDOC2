#include "assistantengine.h"

#include "assistanttext.h"
#include "patientfolder.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QTime>

#include <algorithm>

using namespace AssistantText;

namespace {

const char *kSystemPrompt =
    "Tu es l'assistant du logiciel d'un cabinet médical. Tu transformes le message de l'utilisateur, en "
    "français, en une demande structurée. Tu n'exécutes rien toi-même.\n\n"
    "Actions possibles (champ action) :\n"
    "- create_patient : créer une fiche, enregistrer un nouveau patient\n"
    "- show_patient : chercher un patient, voir sa fiche, son téléphone, son âge\n"
    "- edit_patient : modifier le téléphone, la date de naissance ou le sexe d'un patient existant\n"
    "- add_waiting_room : ajouter un patient à la salle d'attente, signaler son arrivée\n"
    "- remove_waiting_room : retirer un patient de la salle d'attente\n"
    "- pre_consultation : saisir taille, poids ou tension d'un patient\n"
    "- create_appointment : prendre, fixer, ajouter un rendez-vous\n"
    "- cancel_appointment : annuler ou supprimer un rendez-vous\n"
    "- list_appointments : quels sont les rendez-vous, qui vient tel jour\n"
    "- list_waiting_room : qui attend, qui est dans la salle d'attente\n"
    "- start_consultation : commencer la consultation d'un patient, faire entrer un patient\n"
    "- open_page : afficher une page du logiciel (champ page)\n"
    "- help : demande d'aide\n"
    "- unknown : autre chose, ou simple complément d'une demande en cours\n\n"
    "Règles :\n"
    "- Ne remplis un champ que si le message le dit. Mets null partout ailleurs. N'invente rien.\n"
    "- patient_name : le nom du patient tel qu'il est écrit, sans « monsieur » ni « madame ».\n"
    "- Pour create_patient, remplis first_name et last_name.\n"
    "- date et time : recopie les mots du message (« demain », « mardi », « 12/12 », « 10h30 »). Ne calcule "
    "pas la date.\n"
    "- birth_date : la date de naissance telle qu'elle est écrite.\n"
    "- sex : M ou F seulement si le message le dit (homme, femme, monsieur, madame). Jamais d'après le prénom.\n"
    "- label : intitulé d'un rendez-vous qui ne concerne pas un patient (réunion, formation).\n"
    "- note : motif du rendez-vous.\n"
    "- Tension en cmHg (13/8) : convertis en mmHg (130 et 80). Taille en cm.\n\n"
    "Exemples (champs non cités = null) :\n"
    "- « nouveau patient madame Alice Martin née le 3 mars 1985 » -> create_patient, first_name=Alice, "
    "last_name=Martin, sex=F, birth_date=\"3 mars 1985\"\n"
    "- « Paul Durand est arrivé » -> add_waiting_room, patient_name=\"Paul Durand\"\n"
    "- « rendez-vous pour Durand mardi à 10h, renouvellement » -> create_appointment, patient_name=Durand, "
    "date=mardi, time=10h, note=renouvellement\n"
    "- « qui vient demain ? » -> list_appointments, date=demain\n"
    "- « poids 72, tension 13/8 pour Alice Martin » -> pre_consultation, patient_name=\"Alice Martin\", "
    "weight_kg=72, bp_systolic=130, bp_diastolic=80\n"
    "- « plutôt à 11h » -> unknown, time=11h";

const QStringList kActions = {"create_patient",      "show_patient",      "edit_patient",
                              "add_waiting_room",    "remove_waiting_room", "pre_consultation",
                              "create_appointment",  "cancel_appointment",  "list_appointments",
                              "list_waiting_room",   "start_consultation",  "open_page",
                              "help",                "unknown"};

const char *kHelp =
    "Vous pouvez par exemple dire :\n"
    "• Nouveau patient madame Alice Martin née le 3/03/1985\n"
    "• Alice Martin est arrivée\n"
    "• Rendez-vous pour Alice Martin demain à 10h\n"
    "• Qui vient demain ?\n"
    "• Poids 72, tension 13/8 pour Alice Martin\n"
    "• Ouvre la fiche d'Alice Martin\n"
    "Les comptes et les mots de passe se gèrent à la main, dans les menus.";

QJsonObject nullable(const QString &type, const QString &description)
{
    return QJsonObject{{"description", description},
                       {"anyOf", QJsonArray{QJsonObject{{"type", type}}, QJsonObject{{"type", "null"}}}}};
}

QString longDate(const QDate &date)
{
    return QLocale(QLocale::French).toString(date, "dddd d MMMM yyyy");
}

QString todayOr(const QDate &date)
{
    return date == QDate::currentDate() ? QString("aujourd'hui") : longDate(date);
}

QString fullName(const PatientRecord &patient)
{
    return patient.firstName + " " + patient.lastName;
}

QString patientLabel(const PatientRecord &patient)
{
    if (patient.birthDate.isEmpty()) {
        return fullName(patient);
    }
    const QString born = patient.sex == "F" ? "née" : patient.sex == "M" ? "né" : "né(e)";
    return fullName(patient) + " (" + born + " le " + patient.birthDate + ")";
}

QString sexLabel(const QString &sex)
{
    return sex == "F" ? "Féminin" : sex == "M" ? "Masculin" : "—";
}

// Dates, heures et sexe : lus dans le message par notre code, la proposition du modèle n'étant qu'un indice.
QJsonObject cleanIntent(const QJsonObject &raw, const QString &text)
{
    QJsonObject intent;
    for (auto it = raw.begin(); it != raw.end(); ++it) {
        if (it.value().isNull() || (it.value().isString() && it.value().toString().trimmed().isEmpty())) {
            continue;
        }
        intent.insert(it.key(), it.value());
    }

    static const QRegularExpression birthMention(
        "n[ée]e?\\s+le\\s+\\d{1,2}(?:er)?[\\s/.\\-]+[\\wéû]+[\\s/.\\-]+\\d{2,4}",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    QString rest = text;
    rest.remove(birthMention);
    const QString normalizedText = normalize(text);

    const QString saidDate = intent.take("date").toString();
    const bool dateInText = !saidDate.isEmpty() && normalizedText.contains(normalize(saidDate));
    QDate date = parseDate(rest, QDate::currentDate());
    if (!date.isValid() && dateInText) {
        date = parseDate(saidDate, QDate::currentDate());
    }
    if (date.isValid()) {
        intent.insert("date", date.toString(Qt::ISODate));
    } else if (dateInText) {
        intent.insert("date", saidDate); // illisible : on la redemandera
    }

    const QString saidTime = intent.take("time").toString();
    QTime time = parseTime(rest);
    if (!time.isValid() && (normalizedText.contains("heure") || normalizedText.contains("midi"))) {
        time = parseTime(saidTime); // « dix heures » : lu par le modèle
    }
    if (time.isValid()) {
        intent.insert("time", time.toString("HH:mm"));
    }

    // Jamais déduit du prénom : le message doit le dire.
    intent.remove("sex");
    const QString sex = parseSex(text);
    if (!sex.isEmpty()) {
        intent.insert("sex", sex);
    }

    const QRegularExpressionMatch birth = birthMention.match(text);
    if (birth.hasMatch() && !intent.contains("birth_date")) {
        intent.insert("birth_date", birth.captured(0));
    }
    return intent;
}

}

AssistantEngine::AssistantEngine(const QString &currentLogin, UserRole currentRole, QObject *parent)
    : QObject(parent), m_login(currentLogin), m_role(currentRole)
{
    if (isDoctor()) {
        m_doctorLogins = {m_login};
    } else {
        const QList<UserRecord> assignedDoctors = DatabaseManager::getAssignedDoctors(m_login);
        for (const UserRecord &doctor : assignedDoctors) {
            m_doctorLogins.append(doctor.login);
        }
    }
}

QString AssistantEngine::systemPrompt()
{
    return QString::fromUtf8(kSystemPrompt);
}

QJsonObject AssistantEngine::schema()
{
    QJsonArray actions;
    for (const QString &action : kActions) {
        actions.append(action);
    }
    const QJsonArray pages{"home", "agenda", "patients", "waiting_room", "consultations"};

    const QJsonObject properties{
        {"action", QJsonObject{{"type", "string"}, {"enum", actions}}},
        {"patient_name", nullable("string", "Nom du patient concerné")},
        {"first_name", nullable("string", "Prénom (nouveau patient)")},
        {"last_name", nullable("string", "Nom de famille (nouveau patient)")},
        {"birth_date", nullable("string", "Date de naissance telle qu'écrite")},
        {"sex", nullable("string", "M ou F, seulement si dit")},
        {"phone", nullable("string", "Numéro de téléphone")},
        {"date", nullable("string", "Mots désignant le jour")},
        {"time", nullable("string", "Mots désignant l'heure")},
        {"duration_minutes", nullable("integer", "Durée du rendez-vous en minutes")},
        {"doctor_name", nullable("string", "Médecin cité")},
        {"label", nullable("string", "Intitulé d'un rendez-vous sans patient")},
        {"note", nullable("string", "Motif du rendez-vous")},
        {"height_cm", nullable("number", "Taille en cm")},
        {"weight_kg", nullable("number", "Poids en kg")},
        {"bp_systolic", nullable("integer", "Tension systolique en mmHg")},
        {"bp_diastolic", nullable("integer", "Tension diastolique en mmHg")},
        {"page", QJsonObject{{"anyOf", QJsonArray{QJsonObject{{"type", "string"}, {"enum", pages}},
                                                  QJsonObject{{"type", "null"}}}}}}};

    QJsonArray required;
    for (const QString &key : properties.keys()) {
        required.append(key);
    }
    return QJsonObject{{"type", "object"},
                       {"properties", properties},
                       {"required", required},
                       {"additionalProperties", false}};
}

bool AssistantEngine::isDoctor() const
{
    return m_role == UserRole::Medecin || m_role == UserRole::MedecinAdmin;
}

QString AssistantEngine::value(const QString &key) const
{
    const QJsonValue v = m_intent.value(key);
    return v.isDouble() ? QString::number(v.toDouble()) : v.toString().trimmed();
}

QString AssistantEngine::doctorLabel(const QString &login) const
{
    const QList<UserRecord> doctors = DatabaseManager::getDoctors();
    for (const UserRecord &doctor : doctors) {
        if (doctor.login == login) {
            const QString name = (doctor.firstName + " " + doctor.lastName).trimmed();
            return "Dr " + (name.isEmpty() ? login : name);
        }
    }
    return "Dr " + login;
}

void AssistantEngine::reset()
{
    m_intent = QJsonObject();
    m_text.clear();
    m_patientId = -1;
    m_doctorLogin.clear();
    m_awaiting = Awaiting::Nothing;
    m_confirmAction = nullptr;
    m_choiceAction = nullptr;
    m_choiceCount = 0;
    emit clearPrompt();
}

void AssistantEngine::ask(Awaiting awaiting, const QString &question)
{
    m_awaiting = awaiting;
    emit say(question);
}

void AssistantEngine::askConfirmation(const QString &summary, std::function<void()> action)
{
    m_awaiting = Awaiting::Confirmation;
    m_confirmAction = std::move(action);
    emit confirmationRequested(summary);
}

void AssistantEngine::askChoice(const QString &question, const QStringList &labels,
                                std::function<void(int)> action)
{
    m_awaiting = Awaiting::Choice;
    m_choiceAction = std::move(action);
    m_choiceCount = labels.size();

    QStringList numbered;
    for (int i = 0; i < labels.size(); ++i) {
        numbered << QString::number(i + 1) + ". " + labels[i];
    }
    emit say(question + "\n" + numbered.join("\n"));
    emit choicesRequested(labels);
}

void AssistantEngine::finish(const QString &message)
{
    reset();
    emit say(message);
}

bool AssistantEngine::handleReply(const QString &text)
{
    if (isNo(text) && m_awaiting != Awaiting::Nothing) {
        cancel();
        return true;
    }

    // Réponse courte sans la ponctuation que la dictée ajoute.
    QString answer = text.simplified();
    answer.remove(QRegularExpression("[.!?,;]+$"));
    const int words = answer.split(' ', Qt::SkipEmptyParts).size();

    auto complete = [this, &text](const QString &key, const QString &fieldValue) {
        m_intent.insert(key, fieldValue);
        m_text = text;
        process();
        return true;
    };

    switch (m_awaiting) {
    case Awaiting::Nothing:
        if (isYes(text) || isNo(text)) {
            emit say("Il n'y a rien à confirmer pour le moment.");
            return true;
        }
        return false;
    case Awaiting::Confirmation:
        if (isYes(text)) {
            confirm();
            return true;
        }
        return false;
    case Awaiting::Choice: {
        const int index = parseChoice(text, m_choiceCount);
        if (index >= 0) {
            choose(index);
            return true;
        }
        return false;
    }
    case Awaiting::Patient:
        // Seulement si cela ressemble à un patient connu ; sinon c'est peut-être une autre demande.
        if (words <= 4 && !findPatients(answer, DatabaseManager::getAllPatients()).patients.isEmpty()) {
            m_patientId = -1;
            return complete("patient_name", answer);
        }
        return false;
    case Awaiting::FirstName:
        return words <= 3 && complete("first_name", properName(answer));
    case Awaiting::LastName:
        return words <= 4 && complete("last_name", properName(answer));
    case Awaiting::Sex: {
        const QString sex = parseSex(text);
        return !sex.isEmpty() && complete("sex", sex);
    }
    case Awaiting::Date: {
        const QDate date = parseDate(text, QDate::currentDate());
        return date.isValid() && words <= 5 && complete("date", date.toString(Qt::ISODate));
    }
    case Awaiting::Time: {
        const QTime time = parseTime(text);
        return time.isValid() && words <= 5 && complete("time", time.toString("HH:mm"));
    }
    case Awaiting::Details:
        return false;
    }
    return false;
}

QJsonObject AssistantEngine::quickIntent(const QString &text) const
{
    // Motifs volontairement stricts : au moindre mot en plus (médecin, jour, motif), le modèle s'en charge.
    const QString s = normalize(text);
    auto matches = [&s](const QString &pattern) {
        return QRegularExpression("^(?:" + pattern + ")$").match(s);
    };

    if (matches("aide|que sais tu faire|qu est ce que tu sais faire").hasMatch()) {
        return {{"action", "help"}};
    }
    if (matches("qui attend|qui est (?:en|dans la) salle d attente|salle d attente").hasMatch()) {
        return {{"action", "list_waiting_room"}};
    }

    const QString day = "(?:aujourd hui|demain|apres demain|"
                        "(?:lundi|mardi|mercredi|jeudi|vendredi|samedi|dimanche)(?: prochain)?)";
    QRegularExpressionMatch m = matches("(?:qui vient|(?:quels sont )?(?:les |mes )?rendez vous(?: de| d| du| pour)?"
                                        "|(?:ouvre |affiche |montre moi )?l agenda(?: de| d| du))(?: (" +
                                        day + "))?");
    // « ouvre l agenda » seul est une page, « qui vient » ou « rendez vous » seul désigne aujourd'hui.
    if (m.hasMatch() && !(s.contains("agenda") && m.captured(1).isEmpty())) {
        return {{"action", "list_appointments"}};
    }

    m = matches("(?:(?:ouvre|affiche|montre|va a|va sur|retourne a)(?: moi)? )?(?:la page )?(?:l |le |la |les |des )?"
                "(accueil|agenda|patients|fiches patients|salle d attente|consultations)");
    if (m.hasMatch()) {
        const QString name = m.captured(1);
        const QString page = name == "accueil"           ? "home"
                             : name == "agenda"          ? "agenda"
                             : name == "salle d attente" ? "waiting_room"
                             : name == "consultations"   ? "consultations"
                                                         : "patients";
        return {{"action", "open_page"}, {"page", page}};
    }

    // Demandes portant sur un patient : le nom doit correspondre à une fiche existante.
    const QList<QPair<QString, QString>> patientPatterns = {
        {"add_waiting_room", "(.+?) (?:est arrivee?|vient d arriver|est la)"},
        {"add_waiting_room", "(?:ajoute|ajouter|mets|mettre) (.+?) (?:en|a la|dans la|sur la) (?:salle|liste) d attente"},
        {"remove_waiting_room",
         "(?:retire|retirer|enleve|enlever) (.+?) de la (?:salle|liste) d attente"},
        {"show_patient", "(?:ouvre|affiche|montre|montre moi) (?:la )?fiche (?:de |d )(.+)"},
        {"show_patient", "(?:cherche|chercher|trouve) (?:le patient |la patiente )?(.+)"},
        {"start_consultation", "(?:commence|demarre|ouvre|lance) (?:la )?consultation (?:de |d |avec )(.+)"}};
    const QList<PatientRecord> patients = DatabaseManager::getAllPatients();
    for (const auto &pattern : patientPatterns) {
        m = matches(pattern.second);
        if (m.hasMatch() && !findPatients(m.captured(1), patients).patients.isEmpty()) {
            return {{"action", pattern.first}, {"patient_name", m.captured(1)}};
        }
    }
    return {};
}

QString AssistantEngine::modelInput(const QString &text) const
{
    if (m_awaiting == Awaiting::Nothing || m_intent.isEmpty()) {
        return text;
    }
    return "Demande en cours : " +
           QString::fromUtf8(QJsonDocument(m_intent).toJson(QJsonDocument::Compact)) +
           "\nSi le message la complète ou la corrige, réponds action=unknown avec seulement les champs donnés. "
           "S'il demande autre chose, réponds avec la nouvelle action.\n\nMessage :\n" + text;
}

void AssistantEngine::handleIntent(const QJsonObject &raw, const QString &text)
{
    QJsonObject intent = cleanIntent(raw, text);
    const QString action = intent.value("action").toString();
    const bool pending = m_awaiting != Awaiting::Nothing && !m_intent.isEmpty();

    if (pending && (action == "unknown" || action == value("action"))) {
        intent.remove("action");
        if (intent.isEmpty()) {
            emit say("Je n'ai pas compris. Répondez à la question, ou dites « annuler ».");
            return;
        }
        // Un autre nom ou un autre médecin : la recherche précédente ne vaut plus.
        if (intent.contains("patient_name") || intent.contains("first_name") || intent.contains("last_name")) {
            m_patientId = -1;
        }
        if (intent.contains("doctor_name")) {
            m_doctorLogin.clear();
        }
        for (auto it = intent.begin(); it != intent.end(); ++it) {
            m_intent.insert(it.key(), it.value());
        }
        m_text = text;
        process();
        return;
    }

    if (action == "unknown" || !kActions.contains(action)) {
        finish("Je n'ai pas compris la demande.\n\n" + QString::fromUtf8(kHelp));
        return;
    }
    reset();
    m_intent = intent;
    m_text = text;
    process();
}

void AssistantEngine::process()
{
    m_awaiting = Awaiting::Nothing;
    m_confirmAction = nullptr;
    m_choiceAction = nullptr;
    emit clearPrompt();

    const QString action = value("action");
    if (action == "create_patient") createPatient();
    else if (action == "show_patient") showPatient();
    else if (action == "edit_patient") editPatient();
    else if (action == "add_waiting_room") addToWaitingRoom();
    else if (action == "remove_waiting_room") removeFromWaitingRoom();
    else if (action == "pre_consultation") preConsultation();
    else if (action == "create_appointment") createAppointment();
    else if (action == "cancel_appointment") cancelAppointment();
    else if (action == "list_appointments") listAppointments();
    else if (action == "list_waiting_room") listWaitingRoom();
    else if (action == "start_consultation") startConsultation();
    else if (action == "open_page") openPage();
    else finish(QString::fromUtf8(kHelp));
}

void AssistantEngine::confirm()
{
    if (m_awaiting != Awaiting::Confirmation || !m_confirmAction) {
        return;
    }
    const std::function<void()> action = m_confirmAction;
    reset();
    action();
}

void AssistantEngine::cancel()
{
    if (m_awaiting == Awaiting::Nothing) {
        return;
    }
    finish("D'accord, j'annule. Rien n'a été enregistré.");
}

void AssistantEngine::choose(int index)
{
    if (m_awaiting != Awaiting::Choice || !m_choiceAction || index < 0 || index >= m_choiceCount) {
        return;
    }
    const std::function<void(int)> action = m_choiceAction;
    m_awaiting = Awaiting::Nothing;
    m_choiceAction = nullptr;
    emit clearPrompt();
    action(index);
}

bool AssistantEngine::resolvePatient(PatientRecord &patient)
{
    const QList<PatientRecord> patients = DatabaseManager::getAllPatients();
    if (m_patientId > 0) {
        for (const PatientRecord &candidate : patients) {
            if (candidate.id == m_patientId) {
                patient = candidate;
                return true;
            }
        }
    }

    QString name = value("patient_name");
    if (name.isEmpty()) {
        name = (value("first_name") + " " + value("last_name")).trimmed();
    }
    if (name.isEmpty()) {
        ask(Awaiting::Patient, "Pour quel patient ?");
        return false;
    }

    PatientMatch found = findPatients(name, patients);
    const QDate birth = parseBirthDate(value("birth_date"), QDate::currentDate());
    if (found.patients.size() > 1 && birth.isValid()) {
        QList<PatientRecord> sameBirth;
        for (const PatientRecord &candidate : found.patients) {
            if (parseBirthDate(candidate.birthDate, QDate::currentDate()) == birth) {
                sameBirth.append(candidate);
            }
        }
        if (!sameBirth.isEmpty()) {
            found.patients = sameBirth;
        }
    }

    if (found.patients.isEmpty()) {
        ask(Awaiting::Patient, "Je ne trouve aucun patient nommé « " + name +
                                   " ». Redonnez son nom, ou dites « nouveau patient " + name + " ».");
        return false;
    }
    if (found.exact && found.patients.size() == 1) {
        patient = found.patients.first();
        m_patientId = patient.id;
        return true;
    }

    const QList<PatientRecord> candidates = found.patients.mid(0, 6);
    QStringList labels;
    for (const PatientRecord &candidate : candidates) {
        labels << patientLabel(candidate);
    }
    askChoice(found.exact ? "Plusieurs patients correspondent :" : "Voulez-vous dire :", labels,
              [this, candidates](int index) {
                  m_patientId = candidates[index].id;
                  process();
              });
    return false;
}

bool AssistantEngine::resolveDoctor(QString &doctorLogin)
{
    if (!m_doctorLogin.isEmpty()) {
        doctorLogin = m_doctorLogin;
        return true;
    }
    if (m_doctorLogins.isEmpty()) {
        finish("Aucun médecin n'est associé à votre compte. Contactez un administrateur.");
        return false;
    }

    QString name = normalize(value("doctor_name"));
    name.remove(QRegularExpression("\\b(dr|docteur)\\b"));
    QStringList candidates;
    if (!name.trimmed().isEmpty()) {
        const QList<UserRecord> doctors = DatabaseManager::getDoctors();
        for (const UserRecord &doctor : doctors) {
            if (m_doctorLogins.contains(doctor.login) &&
                nameMatches(name, doctor.firstName + " " + doctor.lastName + " " + doctor.login)) {
                candidates << doctor.login;
            }
        }
    }
    if (candidates.isEmpty()) {
        candidates = m_doctorLogins;
    }
    if (candidates.size() == 1) {
        m_doctorLogin = candidates.first();
        doctorLogin = m_doctorLogin;
        return true;
    }

    QStringList labels;
    for (const QString &login : candidates) {
        labels << doctorLabel(login);
    }
    askChoice("Pour quel médecin ?", labels, [this, candidates](int index) {
        m_doctorLogin = candidates[index];
        process();
    });
    return false;
}

bool AssistantEngine::resolveDate(QDate &date, bool defaultToday)
{
    const QString said = value("date");
    if (said.isEmpty()) {
        if (defaultToday) {
            date = QDate::currentDate();
            return true;
        }
        ask(Awaiting::Date, "Pour quel jour ?");
        return false;
    }
    date = parseDate(said, QDate::currentDate());
    if (!date.isValid()) {
        m_intent.remove("date");
        ask(Awaiting::Date, "Je n'ai pas compris la date « " + said + " ». Pour quel jour ?");
        return false;
    }
    return true;
}

QStringList AssistantEngine::waitingDoctors(int patientId, const QDate &date) const
{
    QStringList result;
    for (const QString &doctorLogin : m_doctorLogins) {
        const QList<PatientRecord> waiting =
            DatabaseManager::getWaitingRoomPatients(date.toString(Qt::ISODate), {doctorLogin});
        for (const PatientRecord &patient : waiting) {
            if (patient.id == patientId) {
                result << doctorLogin;
                break;
            }
        }
    }
    return result;
}

void AssistantEngine::createPatient()
{
    QString first = value("first_name");
    QString last = value("last_name");
    if (first.isEmpty() && last.isEmpty()) {
        const QStringList parts = value("patient_name").split(' ', Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            first = parts.first();
            last = parts.mid(1).join(' ');
        } else if (parts.size() == 1) {
            last = parts.first();
        }
        m_intent.insert("first_name", first);
        m_intent.insert("last_name", last);
    }
    first = properName(first);
    last = properName(last);

    if (first.isEmpty()) {
        ask(Awaiting::FirstName, "Quel est son prénom ?");
        return;
    }
    if (last.isEmpty()) {
        ask(Awaiting::LastName, "Quel est son nom de famille ?");
        return;
    }
    const QString sex = value("sex");
    if (sex != "M" && sex != "F") {
        ask(Awaiting::Sex, first + " " + last + " : homme ou femme ?");
        return;
    }

    const QString saidBirth = value("birth_date");
    const QDate birth = parseBirthDate(saidBirth, QDate::currentDate());
    const QString birthText = birth.isValid() ? birth.toString("dd/MM/yyyy") : QString();
    const QString phone = value("phone");

    QString summary = "Créer la fiche patient ?\n\nPrénom : " + first + "\nNom : " + last +
                      "\nSexe : " + sexLabel(sex) + "\nNaissance : " + (birthText.isEmpty() ? "—" : birthText) +
                      "\nTéléphone : " + (phone.isEmpty() ? "—" : phone);
    if (!saidBirth.isEmpty() && !birth.isValid()) {
        summary += "\n\n⚠ Date de naissance non comprise : « " + saidBirth + " ».";
    }
    const PatientMatch same = findPatients(first + " " + last, DatabaseManager::getAllPatients());
    if (same.exact && !same.patients.isEmpty()) {
        summary += "\n\n⚠ Ce nom existe déjà : " + patientLabel(same.patients.first()) + ".";
    }

    askConfirmation(summary, [this, first, last, birthText, phone, sex]() {
        PatientRecord patient;
        patient.firstName = first;
        patient.lastName = last;
        patient.birthDate = birthText;
        patient.phone = phone;
        patient.sex = sex;

        QString error;
        if (!DatabaseManager::createPatient(first, last, birthText, phone, patient.id, error, sex)) {
            finish("La fiche n'a pas pu être créée : " + error);
            return;
        }
        QString message = "Fiche créée : " + patientLabel(patient) + ".";
        // Dossier des ordonnances et examens. Le patient reste enregistré même si sa création échoue.
        if (PatientFolder::ensure(patient, error).isEmpty()) {
            message += "\n⚠ " + error;
        }
        finish(message);
        emit dataChanged();
        emit patientRequested(patient.id);
    });
}

void AssistantEngine::showPatient()
{
    PatientRecord patient;
    if (!resolvePatient(patient)) {
        return;
    }
    finish(patientLabel(patient) + "\nSexe : " + sexLabel(patient.sex) +
           "\nTéléphone : " + (patient.phone.isEmpty() ? "—" : patient.phone));
    emit patientRequested(patient.id);
}

void AssistantEngine::editPatient()
{
    PatientRecord patient;
    if (!resolvePatient(patient)) {
        return;
    }

    PatientRecord updated = patient;
    QStringList changes;

    const QString phone = value("phone");
    if (!phone.isEmpty() && phone != patient.phone) {
        updated.phone = phone;
        changes << "Téléphone : " + (patient.phone.isEmpty() ? "—" : patient.phone) + " → " + phone;
    }
    const QDate birth = parseBirthDate(value("birth_date"), QDate::currentDate());
    if (birth.isValid() && birth.toString("dd/MM/yyyy") != patient.birthDate) {
        updated.birthDate = birth.toString("dd/MM/yyyy");
        changes << "Naissance : " + (patient.birthDate.isEmpty() ? "—" : patient.birthDate) + " → " +
                       updated.birthDate;
    }
    const QString sex = value("sex");
    if (!sex.isEmpty() && sex != patient.sex) {
        updated.sex = sex;
        changes << "Sexe : " + sexLabel(patient.sex) + " → " + sexLabel(sex);
    }

    if (changes.isEmpty()) {
        finish("Je n'ai rien à modifier (je sais changer le téléphone, la naissance et le sexe). "
               "J'ouvre la fiche de " + fullName(patient) + ".");
        emit patientRequested(patient.id);
        return;
    }

    askConfirmation("Modifier la fiche de " + patientLabel(patient) + " ?\n\n" + changes.join("\n"),
                    [this, updated]() {
                        QString error;
                        if (!DatabaseManager::updatePatient(updated.id, updated.firstName, updated.lastName,
                                                            updated.birthDate, updated.phone, error) ||
                            !DatabaseManager::updatePatientDetails(updated.id, updated.sex, updated.path,
                                                                   error)) {
                            finish("La fiche n'a pas pu être modifiée : " + error);
                            return;
                        }
                        finish("Fiche de " + fullName(updated) + " modifiée.");
                        emit dataChanged();
                        emit patientRequested(updated.id);
                    });
}

void AssistantEngine::addToWaitingRoom()
{
    PatientRecord patient;
    QString doctor;
    QDate date;
    if (!resolvePatient(patient) || !resolveDoctor(doctor) || !resolveDate(date, true)) {
        return;
    }

    askConfirmation("Ajouter en salle d'attente ?\n\n" + patientLabel(patient) + "\n" + doctorLabel(doctor) +
                        "\n" + todayOr(date),
                    [this, patient, doctor, date]() {
                        QString error;
                        if (!DatabaseManager::addToWaitingRoom(patient.id, doctor, date.toString(Qt::ISODate),
                                                               error)) {
                            finish(error);
                            return;
                        }
                        finish(fullName(patient) + " est en salle d'attente.");
                        emit dataChanged();
                        emit waitingRoomRequested(date, doctor);
                    });
}

void AssistantEngine::removeFromWaitingRoom()
{
    PatientRecord patient;
    QDate date;
    if (!resolvePatient(patient) || !resolveDate(date, true)) {
        return;
    }
    const QStringList doctors = waitingDoctors(patient.id, date);
    if (doctors.isEmpty()) {
        finish(fullName(patient) + " n'est pas en salle d'attente " + todayOr(date) + ".");
        return;
    }
    QString doctor = doctors.first();
    if (doctors.size() > 1 && !resolveDoctor(doctor)) {
        return;
    }

    askConfirmation("Retirer de la salle d'attente ?\n\n" + patientLabel(patient) + "\n" + doctorLabel(doctor),
                    [this, patient, doctor, date]() {
                        QString error;
                        if (!DatabaseManager::removeFromWaitingRoom(patient.id, doctor,
                                                                    date.toString(Qt::ISODate), error)) {
                            finish(error);
                            return;
                        }
                        finish(fullName(patient) + " a été retiré(e) de la salle d'attente.");
                        emit dataChanged();
                    });
}

void AssistantEngine::preConsultation()
{
    PatientRecord patient;
    if (!resolvePatient(patient)) {
        return;
    }
    const QDate today = QDate::currentDate();
    const QStringList doctors = waitingDoctors(patient.id, today);
    if (doctors.isEmpty()) {
        finish(fullName(patient) + " n'est pas en salle d'attente aujourd'hui. Dites d'abord « " +
               fullName(patient) + " est arrivé ».");
        return;
    }
    QString doctor = doctors.first();
    if (doctors.size() > 1 && !resolveDoctor(doctor)) {
        return;
    }

    auto number = [this](const char *key) -> QVariant {
        const QJsonValue v = m_intent.value(key);
        return v.isDouble() && v.toDouble() > 0 ? QVariant(v.toDouble()) : QVariant();
    };
    QVariant height = number("height_cm");
    QVariant weight = number("weight_kg");
    QVariant systolic = number("bp_systolic");
    QVariant diastolic = number("bp_diastolic");
    if (height.isNull() && weight.isNull() && systolic.isNull() && diastolic.isNull()) {
        ask(Awaiting::Details, "Quelles mesures pour " + fullName(patient) + " ? (taille, poids, tension)");
        return;
    }
    // Taille dite en mètres, tension dite en cmHg.
    if (!height.isNull() && height.toDouble() < 3) {
        height = height.toDouble() * 100;
    }
    if (!systolic.isNull() && !diastolic.isNull() && systolic.toDouble() <= 30 && diastolic.toDouble() <= 20) {
        systolic = systolic.toDouble() * 10;
        diastolic = diastolic.toDouble() * 10;
    }

    // Une nouvelle saisie complète la précédente sans l'effacer.
    const PreConsultationRecord existing =
        DatabaseManager::getPreConsultation(patient.id, doctor, today.toString(Qt::ISODate));
    PreConsultationRecord merged;
    merged.heightCm = height.isNull() ? existing.heightCm : height;
    merged.weightKg = weight.isNull() ? existing.weightKg : weight;
    merged.bpSystolic = systolic.isNull() ? existing.bpSystolic : systolic;
    merged.bpDiastolic = diastolic.isNull() ? existing.bpDiastolic : diastolic;

    askConfirmation("Enregistrer la pré-consultation ?\n\n" + patientLabel(patient) + "\n" +
                        merged.summary().replace(" — ", "\n"),
                    [this, patient, doctor, today, merged]() {
                        QString error;
                        if (!DatabaseManager::savePreConsultation(
                                patient.id, doctor, today.toString(Qt::ISODate), merged.weightKg, merged.heightCm,
                                merged.bpSystolic, merged.bpDiastolic, m_login, error)) {
                            finish(error);
                            return;
                        }
                        finish("Pré-consultation de " + fullName(patient) + " enregistrée.");
                        emit dataChanged();
                    });
}

void AssistantEngine::createAppointment()
{
    // Le modèle prend parfois un nom de famille pour un intitulé : un rendez-vous sans patient n'est admis que
    // pour les intitulés reconnus, tout le reste est cherché parmi les patients.
    static const QRegularExpression notAPatient(
        "\\b(reunion|formation|conge|conges|pause|absence|dejeuner|seminaire|congres|garde|visite|laboratoire)\\b");
    QString label = value("label");
    QString name = value("patient_name");
    if (label.isEmpty() && normalize(name).contains(notAPatient)) {
        label = name;
    }
    const bool other = normalize(label).contains(notAPatient) && (name.isEmpty() || name == label);
    if (!other && name.isEmpty() && !label.isEmpty()) {
        m_intent.insert("patient_name", label);
    }

    PatientRecord patient;
    QString doctor;
    QDate date;
    if (!other && !resolvePatient(patient)) {
        return;
    }
    if (!resolveDoctor(doctor) || !resolveDate(date, false)) {
        return;
    }
    const QTime time = QTime::fromString(value("time"), "HH:mm");
    if (!time.isValid()) {
        ask(Awaiting::Time, "À quelle heure ?");
        return;
    }
    int duration = qRound(m_intent.value("duration_minutes").toDouble());
    if (duration < 5 || duration > 240) {
        duration = 30;
    }
    const QString note = value("note");
    const QString subject = other ? properName(label) : patientLabel(patient);

    QString summary = "Créer ce rendez-vous ?\n\n" + subject + "\n" + longDate(date) + " à " +
                      time.toString("HH:mm") + " (" + QString::number(duration) + " min)\n" + doctorLabel(doctor);
    if (!note.isEmpty()) {
        summary += "\nMotif : " + note;
    }
    if (date < QDate::currentDate()) {
        summary += "\n\n⚠ Cette date est passée.";
    }
    const int begin = time.hour() * 60 + time.minute();
    const QList<AppointmentRecord> sameDay =
        DatabaseManager::getAppointmentsForDate(date.toString(Qt::ISODate), {doctor});
    for (const AppointmentRecord &appointment : sameDay) {
        const QTime start = QTime::fromString(appointment.startTime, "HH:mm");
        const int otherBegin = start.hour() * 60 + start.minute();
        if (begin < otherBegin + appointment.durationMinutes && otherBegin < begin + duration) {
            summary += "\n\n⚠ Chevauche " + appointment.patientName + " à " + appointment.startTime + ".";
            break;
        }
    }

    askConfirmation(summary, [this, other, label, patient, doctor, date, time, duration, note]() {
        QString error;
        const QString day = date.toString(Qt::ISODate);
        const QString start = time.toString("HH:mm");
        const bool created =
            other ? DatabaseManager::createOtherAppointment(properName(label), doctor, day, start, duration, note,
                                                            error)
                  : DatabaseManager::createAppointment(patient.id, fullName(patient), doctor, day, start,
                                                       duration, note, error);
        if (!created) {
            finish(error);
            return;
        }
        finish("Rendez-vous créé : " + longDate(date) + " à " + start + ".");
        emit dataChanged();
        emit agendaRequested(date);
    });
}

void AssistantEngine::cancelAppointment()
{
    QString name = value("patient_name");
    if (name.isEmpty()) {
        name = value("label");
    }
    const QDate date = parseDate(value("date"), QDate::currentDate());
    const QString time = value("time");
    if (name.isEmpty() && !date.isValid() && time.isEmpty()) {
        ask(Awaiting::Details, "Quel rendez-vous ? Donnez le patient, le jour ou l'heure.");
        return;
    }

    QStringList days;
    if (date.isValid()) {
        days << date.toString(Qt::ISODate);
    } else {
        const QString today = QDate::currentDate().toString(Qt::ISODate);
        const QStringList all = DatabaseManager::getAppointmentDates(m_doctorLogins);
        for (const QString &day : all) {
            if (day >= today) {
                days << day;
            }
        }
        std::sort(days.begin(), days.end());
    }

    QList<AppointmentRecord> found;
    QStringList labels;
    for (const QString &day : days) {
        const QList<AppointmentRecord> appointments =
            DatabaseManager::getAppointmentsForDate(day, m_doctorLogins);
        for (const AppointmentRecord &appointment : appointments) {
            if ((!name.isEmpty() && !nameMatches(name, appointment.patientName)) ||
                (!time.isEmpty() && appointment.startTime != time)) {
                continue;
            }
            found << appointment;
            labels << appointment.patientName + " — " + longDate(QDate::fromString(day, Qt::ISODate)) + " à " +
                          appointment.startTime;
        }
    }

    if (found.isEmpty()) {
        finish("Aucun rendez-vous à venir ne correspond.");
        return;
    }
    if (found.size() > 6) {
        ask(Awaiting::Details, "Plusieurs rendez-vous correspondent. Précisez le patient, le jour ou l'heure.");
        return;
    }

    auto confirmOne = [this](const AppointmentRecord &appointment, const QString &label) {
        askConfirmation("Supprimer ce rendez-vous ?\n\n" + label + "\n" + doctorLabel(appointment.doctorLogin),
                        [this, appointment]() {
                            QString error;
                            if (!DatabaseManager::deleteAppointment(appointment.id, error)) {
                                finish(error);
                                return;
                            }
                            finish("Rendez-vous supprimé.");
                            emit dataChanged();
                        });
    };
    if (found.size() == 1) {
        confirmOne(found.first(), labels.first());
        return;
    }
    askChoice("Lequel ?", labels,
              [found, labels, confirmOne](int index) { confirmOne(found[index], labels[index]); });
}

void AssistantEngine::listAppointments()
{
    QDate date;
    if (!resolveDate(date, true)) {
        return;
    }
    const QList<AppointmentRecord> appointments =
        DatabaseManager::getAppointmentsForDate(date.toString(Qt::ISODate), m_doctorLogins);

    QStringList lines;
    for (const AppointmentRecord &appointment : appointments) {
        QString line = appointment.startTime + " — " + appointment.patientName;
        if (m_doctorLogins.size() > 1) {
            line += " (" + doctorLabel(appointment.doctorLogin) + ")";
        }
        if (!appointment.notes.isEmpty()) {
            line += " : " + appointment.notes;
        }
        lines << line;
    }
    finish(lines.isEmpty() ? "Aucun rendez-vous " + todayOr(date) + "."
                           : "Rendez-vous " + todayOr(date) + " :\n" + lines.join("\n"));
    emit agendaRequested(date);
}

void AssistantEngine::listWaitingRoom()
{
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    QStringList lines;
    for (const QString &doctor : m_doctorLogins) {
        const QList<PatientRecord> waiting = DatabaseManager::getWaitingRoomPatients(today, {doctor});
        for (const PatientRecord &patient : waiting) {
            QString line = fullName(patient);
            if (DatabaseManager::getPreConsultation(patient.id, doctor, today).done) {
                line = "✔ " + line;
            }
            if (m_doctorLogins.size() > 1) {
                line += " (" + doctorLabel(doctor) + ")";
            }
            lines << line;
        }
    }
    finish(lines.isEmpty() ? "La salle d'attente est vide."
                           : "En salle d'attente (✔ = pré-consultation faite) :\n" + lines.join("\n"));
    if (!m_doctorLogins.isEmpty()) {
        emit waitingRoomRequested(QDate::currentDate(), m_doctorLogins.first());
    }
}

void AssistantEngine::startConsultation()
{
    if (!isDoctor()) {
        finish("Seul un médecin peut démarrer une consultation.");
        return;
    }
    PatientRecord patient;
    if (!resolvePatient(patient)) {
        return;
    }
    QString summary = "Démarrer la consultation ?\n\n" + patientLabel(patient);
    if (waitingDoctors(patient.id, QDate::currentDate()).isEmpty()) {
        summary += "\n\n⚠ Ce patient n'est pas en salle d'attente.";
    }
    askConfirmation(summary, [this, patient]() {
        finish("Consultation de " + fullName(patient) + " ouverte.");
        emit consultationRequested(patient, m_login);
    });
}

void AssistantEngine::openPage()
{
    const QString page = value("page");
    Page target = Page::Home;
    if (page == "agenda") {
        target = Page::Agenda;
    } else if (page == "patients") {
        target = Page::Patients;
    } else if (page == "waiting_room") {
        target = Page::WaitingRoom;
    } else if (page == "consultations") {
        if (!isDoctor()) {
            finish("La page des consultations est réservée aux médecins.");
            return;
        }
        target = Page::Consultations;
    }
    finish("Voilà.");
    emit pageRequested(target);
}
