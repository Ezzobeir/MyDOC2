#include "voicerecorder.h"

#include <QDir>
#include <QFile>
#include <QtEndian>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

#ifdef Q_OS_WIN
bool mci(const QString &command, QString &errorMessage)
{
    const std::wstring text = command.toStdWString();
    const MCIERROR code = mciSendStringW(text.c_str(), nullptr, 0, nullptr);
    if (code == 0) {
        return true;
    }

    wchar_t description[256] = {};
    mciGetErrorStringW(code, description, 256);
    errorMessage = "Micro inutilisable : " + QString::fromWCharArray(description) +
                   "\nVérifiez qu'un micro est branché et autorisé (Paramètres > Confidentialité > Microphone).";
    return false;
}

const char *kAlias = "mydocvoix";
#endif

}

VoiceRecorder::VoiceRecorder(QObject *parent) : QObject(parent)
{
}

VoiceRecorder::~VoiceRecorder()
{
    cancel();
}

bool VoiceRecorder::isSupported()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

double VoiceRecorder::peakLevel(const QString &wavPath)
{
    QFile file(wavPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return -1;
    }
    const QByteArray data = file.readAll();
    if (data.size() < 12 || !data.startsWith("RIFF") || data.mid(8, 4) != "WAVE") {
        return -1;
    }

    // Parcours des blocs jusqu'aux échantillons ("data").
    qsizetype offset = 12;
    while (offset + 8 <= data.size()) {
        const quint32 size = qFromLittleEndian<quint32>(data.constData() + offset + 4);
        if (data.mid(offset, 4) == "data") {
            const qsizetype end = qMin<qsizetype>(data.size(), offset + 8 + qsizetype(size));
            int peak = 0;
            for (qsizetype i = offset + 8; i + 1 < end; i += 2) {
                peak = qMax(peak, qAbs(int(qFromLittleEndian<qint16>(data.constData() + i))));
            }
            return peak / 32768.0;
        }
        offset += 8 + qsizetype(size) + (size & 1);
    }
    return -1;
}

bool VoiceRecorder::start(QString &errorMessage)
{
#ifdef Q_OS_WIN
    cancel();
    const QString alias = kAlias;
    if (!mci("open new type waveaudio alias " + alias, errorMessage)) {
        return false;
    }
    if (!mci("set " + alias +
                 " time format ms bitspersample 16 channels 1 samplespersec 16000 bytespersec 32000 alignment 2",
             errorMessage) ||
        !mci("record " + alias, errorMessage)) {
        QString ignored;
        mci("close " + alias, ignored);
        return false;
    }
    m_recording = true;
    return true;
#else
    errorMessage = "L'enregistrement vocal n'est pas disponible sur ce système.";
    return false;
#endif
}

bool VoiceRecorder::stop(const QString &wavPath, QString &errorMessage)
{
#ifdef Q_OS_WIN
    if (!m_recording) {
        errorMessage = "Aucun enregistrement en cours.";
        return false;
    }
    m_recording = false;

    const QString alias = kAlias;
    QFile::remove(wavPath);
    const bool ok = mci("stop " + alias, errorMessage) &&
                    mci("save " + alias + " \"" + QDir::toNativeSeparators(wavPath) + "\"", errorMessage);
    QString ignored;
    mci("close " + alias, ignored);
    return ok;
#else
    Q_UNUSED(wavPath);
    errorMessage = "L'enregistrement vocal n'est pas disponible sur ce système.";
    return false;
#endif
}

void VoiceRecorder::cancel()
{
#ifdef Q_OS_WIN
    if (m_recording) {
        m_recording = false;
        QString ignored;
        mci(QString("close ") + kAlias, ignored);
    }
#endif
}
