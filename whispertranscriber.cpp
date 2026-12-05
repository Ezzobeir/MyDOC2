#include "whispertranscriber.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

namespace {

const int kTimeoutMs = 120000;

// Vocabulaire fourni au modèle : améliore la reconnaissance des termes médicaux.
const char *kVocabulary = "Consultation médicale : toux, tension artérielle, glycémie, température, symptômes, "
                          "diagnostic, amoxicilline, paracétamol.";

QString configuredPath(const QString &key, const QString &defaultFileName)
{
    QSettings settings(WhisperTranscriber::configPath(), QSettings::IniFormat);
    const QString configured = settings.value(key).toString().trimmed();
    if (!configured.isEmpty()) {
        return configured;
    }
    return QCoreApplication::applicationDirPath() + "/whisper/" + defaultFileName;
}

}

WhisperTranscriber::WhisperTranscriber(QObject *parent) : QObject(parent), m_timeout(new QTimer(this))
{
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this]() {
        finish(QString(), "La transcription a pris trop de temps et a été abandonnée.");
    });
}

WhisperTranscriber::~WhisperTranscriber()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(2000);
        QFile::remove(m_wavPath);
    }
}

QString WhisperTranscriber::configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/whisper.ini";
}

QString WhisperTranscriber::programPath() const
{
    return configuredPath("Whisper/Programme", "whisper-cli.exe");
}

QString WhisperTranscriber::modelPath() const
{
    return configuredPath("Whisper/Modele", "ggml-small-q5_1.bin");
}

QString WhisperTranscriber::configurationProblem() const
{
    QStringList missing;
    if (!QFileInfo::exists(programPath())) {
        missing << "programme : " + QDir::toNativeSeparators(programPath());
    }
    if (!QFileInfo::exists(modelPath())) {
        missing << "modèle : " + QDir::toNativeSeparators(modelPath());
    }
    if (missing.isEmpty()) {
        return QString();
    }
    return "Reconnaissance vocale non installée. Fichiers introuvables :\n" + missing.join("\n") +
           "\nIndiquez leur emplacement dans " + QDir::toNativeSeparators(configPath());
}

void WhisperTranscriber::transcribe(const QString &wavPath)
{
    if (m_process) {
        return;
    }
    m_wavPath = wavPath;

    const QString problem = configurationProblem();
    if (!problem.isEmpty()) {
        finish(QString(), problem);
        return;
    }

    // La moitié des processeurs logiques correspond en général aux cœurs physiques.
    const int threads = qBound(1, QThread::idealThreadCount() / 2, 8);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || exitCode != 0) {
            finish(QString(), "La transcription a échoué (code " + QString::number(exitCode) + ").");
            return;
        }
        finish(QString::fromUtf8(m_process->readAllStandardOutput()).simplified(), QString());
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        // Les autres erreurs sont suivies du signal finished.
        if (error == QProcess::FailedToStart) {
            finish(QString(), "Impossible de lancer " + QDir::toNativeSeparators(programPath()) +
                                  " (bloqué par l'antivirus ?).");
        }
    });

    m_timeout->start(kTimeoutMs);
    m_process->start(programPath(), {"-m", modelPath(), "-f", wavPath, "-l", "fr", "-nt", "-np", "-t",
                                     QString::number(threads), "--prompt", QString::fromUtf8(kVocabulary)});
}

void WhisperTranscriber::finish(const QString &text, const QString &errorMessage)
{
    m_timeout->stop();
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(2000);
        }
        m_process->deleteLater();
        m_process = nullptr;
    }
    QFile::remove(m_wavPath);

    if (!errorMessage.isEmpty()) {
        emit failed(errorMessage);
    } else {
        emit transcribed(text);
    }
}
