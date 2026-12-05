#ifndef VOICERECORDER_H
#define VOICERECORDER_H

#include <QObject>
#include <QString>

// Enregistrement du micro dans un fichier WAV 16 kHz mono (format attendu par Whisper).
// Disponible sous Windows uniquement (fonction audio MCI, sans module Qt supplémentaire).
class VoiceRecorder : public QObject
{
    Q_OBJECT

public:
    explicit VoiceRecorder(QObject *parent = nullptr);
    ~VoiceRecorder() override;

    static bool isSupported();

    // Niveau maximal d'un WAV 16 bits, entre 0 et 1 ; -1 si le fichier est illisible.
    static double peakLevel(const QString &wavPath);

    bool isRecording() const { return m_recording; }

    bool start(QString &errorMessage);
    // Arrête et écrit l'enregistrement dans wavPath.
    bool stop(const QString &wavPath, QString &errorMessage);
    // Arrête sans rien conserver.
    void cancel();

private:
    bool m_recording = false;
};

#endif // VOICERECORDER_H
