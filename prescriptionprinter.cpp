#include "prescriptionprinter.h"

#include "cabinetconfig.h"

#include <QAbstractTextDocumentLayout>
#include <QDate>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPrinter>
#include <QTextDocument>

namespace {

QString setting(const QString &key)
{
    return CabinetConfig::value(key);
}

// Valeur propre au médecin (section [login]) si elle existe, sinon valeur commune de [Cabinet].
QString doctorSetting(const QString &login, const QString &key)
{
    const QString own = setting(login + "/" + key);
    return own.isEmpty() ? setting("Cabinet/" + key) : own;
}

QString ageText(const QString &birthDate, const QDate &onDate)
{
    QDate birth = QDate::fromString(birthDate.trimmed(), "d/M/yyyy");
    if (!birth.isValid()) {
        birth = QDate::fromString(birthDate.trimmed(), Qt::ISODate);
    }
    if (!birth.isValid() || birth > onDate) {
        return QString();
    }

    int months = (onDate.year() - birth.year()) * 12 + onDate.month() - birth.month();
    if (onDate.day() < birth.day()) {
        --months;
    }
    // Avant deux ans, l'âge en mois est plus utile pour la posologie.
    return months < 24 ? QString::number(months) + " mois" : QString::number(months / 12) + " ans";
}

QString line(const QString &text, const QString &style = QString())
{
    if (text.isEmpty()) {
        return QString();
    }
    return "<div style='" + style + "'>" + text.toHtmlEscaped() + "</div>";
}

QString toHtml(const PrescriptionData &data)
{
    const QString specialty = doctorSetting(data.doctorLogin, "Specialite");
    const QString orderNumber = doctorSetting(data.doctorLogin, "NumeroOrdre");
    const QString phone = setting("Cabinet/Telephone");

    QString html;
    html += line("Dr " + data.doctorName, "font-size: 14pt; font-weight: bold;");
    html += line(specialty);
    html += line(setting("Cabinet/Nom"));
    html += line(setting("Cabinet/Adresse"));
    html += line(phone.isEmpty() ? QString() : "Tél. : " + phone);
    html += line(orderNumber.isEmpty() ? QString() : "N° d'inscription à l'Ordre : " + orderNumber);
    html += "<hr>";

    const QString city = setting("Cabinet/Ville");
    const QString date = data.date.toString("dd/MM/yyyy");
    html += "<p align='right'>" + (city.isEmpty() ? "Le " + date : city.toHtmlEscaped() + ", le " + date) + "</p>";

    html += line("Patient : " + data.patientName, "font-weight: bold;");
    QStringList details;
    if (!data.birthDate.isEmpty()) {
        QString birth = "Né(e) le " + data.birthDate;
        const QString age = ageText(data.birthDate, data.date.date());
        if (!age.isEmpty()) {
            birth += " (" + age + ")";
        }
        details << birth;
    }
    if (!data.weightKg.isEmpty()) {
        details << "Poids : " + data.weightKg + " kg";
    }
    html += line(details.join(" — "));

    html += "<h2 align='center'>ORDONNANCE</h2>";
    html += "<div style='white-space: pre-wrap; font-size: 11pt;'>" + data.text.toHtmlEscaped() + "</div>";
    return html;
}

}

namespace PrescriptionPrinter {

QString configPath()
{
    return CabinetConfig::path();
}

bool headerIsIncomplete()
{
    return setting("Cabinet/Adresse").isEmpty() && setting("Cabinet/Telephone").isEmpty();
}

void configure(QPrinter &printer)
{
    const bool a4 = setting("Cabinet/Format").compare("A4", Qt::CaseInsensitive) == 0;
    printer.setPageSize(QPageSize(a4 ? QPageSize::A4 : QPageSize::A5));
    printer.setPageOrientation(QPageLayout::Portrait);
    printer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
}

bool render(QPrinter &printer, const PrescriptionData &data)
{
    QPainter painter;
    if (!painter.begin(&printer)) {
        return false;
    }

    const QSizeF page = printer.pageLayout().paintRectPixels(printer.resolution()).size();
    const qreal pixelsPerMm = printer.resolution() / 25.4;
    // Bas de page réservé à la signature et au cachet.
    const qreal footerHeight = 30 * pixelsPerMm;
    const qreal bodyHeight = page.height() - footerHeight;

    QTextDocument document;
    document.documentLayout()->setPaintDevice(&printer);
    document.setDocumentMargin(0);
    document.setDefaultFont(QFont("Arial", 10));
    document.setHtml(toHtml(data));
    document.setPageSize(QSizeF(page.width(), bodyHeight));

    const int pageCount = document.pageCount();
    for (int i = 0; i < pageCount; ++i) {
        if (i > 0 && !printer.newPage()) {
            return false;
        }

        painter.save();
        painter.translate(0, -i * bodyHeight);
        document.drawContents(&painter, QRectF(0, i * bodyHeight, page.width(), bodyHeight));
        painter.restore();

        painter.setFont(QFont("Arial", 9));
        painter.drawText(QRectF(page.width() / 2, bodyHeight + 4 * pixelsPerMm, page.width() / 2, 6 * pixelsPerMm),
                         Qt::AlignRight | Qt::AlignTop, "Signature et cachet");
        if (pageCount > 1) {
            // Chaque feuille doit rester identifiable si elles sont séparées.
            painter.drawText(QRectF(0, page.height() - 6 * pixelsPerMm, page.width(), 6 * pixelsPerMm),
                             Qt::AlignLeft | Qt::AlignBottom,
                             data.patientName + " — " + data.date.toString("dd/MM/yyyy") +
                                 QString(" — page %1/%2").arg(i + 1).arg(pageCount));
        }
    }

    return painter.end();
}

}
