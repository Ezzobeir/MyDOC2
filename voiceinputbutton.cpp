#include "voiceinputbutton.h"

#include "voicerecorder.h"
#include "whispertranscriber.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTimer>

VoiceInputButton::VoiceInputButton(QWidget *parent)
    : QPushButton(parent)
    , m_recorder(new VoiceRecorder(this))
    , m_transcriber(new WhisperTranscriber(this))
    , m_limit(new QTimer(this))
{
    m_limit->setSingleShot(true);
    m_limit->setInterval(60000);
    connect(m_limit, &QTimer::timeout, this, &VoiceInputButton::stopRecording);
    connect(this, &QPushButton::clicked, this, &VoiceInputButton::toggle);

    connect(m_transcriber, &WhisperTranscriber::transcribed, this, [this](const QString &text) {
        reset();
        if (text.isEmpty()) {
            emit failed("Aucune parole reconnue. Réessayez.");
        } else {
            emit textReady(text);
        }
    });
    connect(m_transcriber, &WhisperTranscriber::failed, this, [this](const QString &message) {
        reset();
        emit failed(message);
    });

    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    setAutoDefault(false);
    if (!VoiceRecorder::isSupported()) {
        setVisible(false);
    }
    reset();
}

void VoiceInputButton::toggle()
{
    if (!VoiceRecorder::isSupported() || m_transcriber->isBusy()) {
        return;
    }
    if (m_recorder->isRecording()) {
        stopRecording();
        return;
    }

    // Vérifié avant de parler, pour ne pas faire dicter inutilement.
    QString problem = m_transcriber->configurationProblem();
    if (!problem.isEmpty() || !m_recorder->start(problem)) {
        emit failed(problem);
        return;
    }

    setText("⏹ Arrêter");
    setStyleSheet("background-color: #B91C1C;");
    m_limit->start();
}

void VoiceInputButton::stopRecording()
{
    if (!m_recorder->isRecording()) {
        return;
    }
    m_limit->stop();

    const QString wavPath =
        QDir::temp().filePath(QString("mydoc-voix-%1.wav").arg(QCoreApplication::applicationPid()));
    QString errorMessage;
    if (!m_recorder->stop(wavPath, errorMessage)) {
        QFile::remove(wavPath);
        reset();
        emit failed(errorMessage);
        return;
    }

    // Sur un silence, Whisper invente du texte : on ne le lui envoie pas.
    const double level = VoiceRecorder::peakLevel(wavPath);
    if (level >= 0 && level < 0.015) {
        QFile::remove(wavPath);
        reset();
        emit failed("Aucun son capté. Vérifiez le micro et son volume dans les paramètres de Windows.");
        return;
    }

    setStyleSheet(QString());
    setText("Transcription…");
    setEnabled(false);
    m_transcriber->transcribe(wavPath);
}

void VoiceInputButton::reset()
{
    setStyleSheet(QString());
    setText("🎤 Parler");
    setEnabled(true);
}
