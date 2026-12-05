#ifndef CABINETCONFIG_H
#define CABINETCONFIG_H

#include <QString>

// Informations du cabinet, lues dans le fichier cabinet.ini à côté de cabinet.db (voir cabinet.ini.example).
namespace CabinetConfig {

QString path();

// Valeur d'une clé "Section/Nom", ou chaîne vide si elle est absente.
QString value(const QString &key);

}

#endif // CABINETCONFIG_H
