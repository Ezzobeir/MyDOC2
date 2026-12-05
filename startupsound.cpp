#include "startupsound.h"

#include "cabinetconfig.h"

#include <QByteArray>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QtMath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

// Carillon de deux notes (mi puis la), généré en mémoire au format WAV PCM 16 bits mono.
QByteArray chimeWav()
{
    const int rate = 22050;
    const int sampleCount = rate * 9 / 10;

    QByteArray wav;
    QDataStream out(&wav, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    const quint32 dataSize = sampleCount * 2;
    out.writeRawData("RIFF", 4);
    out << quint32(36 + dataSize);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2)
        << quint16(16);
    out.writeRawData("data", 4);
    out << dataSize;

    auto note = [](double t, double start, double frequency) {
        if (t < start) {
            return 0.0;
        }
        const double age = t - start;
        // Attaque courte puis extinction progressive, pour éviter les claquements.
        const double envelope = qMin(1.0, age / 0.01) * qExp(-age * 5.0);
        return envelope * qSin(2.0 * M_PI * frequency * age);
    };

    for (int i = 0; i < sampleCount; ++i) {
        const double t = double(i) / rate;
        const double fadeOut = qMin(1.0, double(sampleCount - i) / (rate * 0.05));
        const double sample = 0.22 * fadeOut * (note(t, 0.0, 659.25) + note(t, 0.18, 880.0));
        out << qint16(sample * 32767);
    }

    return wav;
}

}

namespace StartupSound {

void play()
{
    const QString setting = CabinetConfig::value("Cabinet/Son");
    if (setting.compare("non", Qt::CaseInsensitive) == 0) {
        return;
    }

#ifdef Q_OS_WIN
    if (!setting.isEmpty() && QFileInfo::exists(setting)) {
        const std::wstring file = QDir::toNativeSeparators(setting).toStdWString();
        PlaySoundW(file.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
        return;
    }

    // La lecture est asynchrone : les données doivent rester en mémoire.
    static const QByteArray chime = chimeWav();
    PlaySoundW(reinterpret_cast<LPCWSTR>(chime.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#endif
}

}
