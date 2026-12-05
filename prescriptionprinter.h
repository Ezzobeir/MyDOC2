#ifndef PRESCRIPTIONPRINTER_H
#define PRESCRIPTIONPRINTER_H

#include <QDateTime>
#include <QString>

class QPrinter;

struct PrescriptionData {
    QString patientName;
    QString birthDate; // jj/mm/aaaa (facultatif)
    QString weightKg;  // facultatif
    QString doctorLogin;
    QString doctorName;
    QString text;
    QDateTime date;
};

// Mise en page d'une ordonnance (imprimante, aperçu ou PDF).
//
// Configuration (facultative) : fichier cabinet.ini à côté de cabinet.db, voir cabinet.ini.example.
// Un champ absent n'apparaît pas sur l'ordonnance.
namespace PrescriptionPrinter {

QString configPath();

// Vrai si ni l'adresse ni le téléphone du cabinet ne sont renseignés.
bool headerIsIncomplete();

// Format de page (A5 par défaut, ou A4 selon cabinet.ini) et marges.
void configure(QPrinter &printer);

// Dessine l'ordonnance sur l'imprimante configurée. Faux si l'impression ne peut pas démarrer.
bool render(QPrinter &printer, const PrescriptionData &data);

}

#endif // PRESCRIPTIONPRINTER_H
