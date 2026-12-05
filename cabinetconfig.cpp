#include "cabinetconfig.h"

#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

namespace CabinetConfig {

QString path()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/cabinet.ini";
}

QString value(const QString &key)
{
    QSettings settings(path(), QSettings::IniFormat);
    // QSettings lit une valeur contenant des virgules comme une liste : on la recompose.
    return settings.value(key).toStringList().join(", ").trimmed();
}

}
