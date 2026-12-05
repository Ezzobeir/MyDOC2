#ifndef ASSISTANTTEXT_H
#define ASSISTANTTEXT_H

#include <QDate>
#include <QList>
#include <QString>
#include <QTime>

#include "databasemanager.h"

// Lecture des réponses en français pour l'assistant. Dates, heures et patients sont interprétés ici, par du
// code prévisible, et non par le modèle de langage.
namespace AssistantText {

// Minuscules, sans accents ni ponctuation, espaces simples. Sert à comparer.
QString normalize(const QString &text);

// « demain », « mardi prochain », « dans 3 jours », « 12/12 », « 12 décembre »... Date invalide si illisible.
// Sans année, la date est la prochaine à venir.
QDate parseDate(const QString &text, const QDate &today);

// Date complète (année obligatoire), passée : « 12/03/1980 », « 12 mars 1980 ».
QDate parseBirthDate(const QString &text, const QDate &today);

// « 10h », « 10 h 30 », « 14:15 », « 9 heures et quart », « midi ».
QTime parseTime(const QString &text);

// "M", "F" ou vide.
QString parseSex(const QString &text);

bool isYes(const QString &text);
bool isNo(const QString &text);

// « 2 », « le deuxième » : indice à partir de 0, ou -1.
int parseChoice(const QString &text, int count);

// Met une majuscule à chaque partie d'un nom dicté tout en minuscules ou tout en majuscules.
QString properName(const QString &name);

struct PatientMatch {
    QList<PatientRecord> patients;
    bool exact = false; // faux : noms seulement ressemblants, à faire confirmer
};

// Patients dont le nom correspond (accents, ordre prénom/nom et petites fautes tolérés).
PatientMatch findPatients(const QString &query, const QList<PatientRecord> &patients);

// Vrai si tous les mots de query se retrouvent dans name (petites fautes tolérées).
bool nameMatches(const QString &query, const QString &name);

}

#endif // ASSISTANTTEXT_H
