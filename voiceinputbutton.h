#ifndef VOICEINPUTBUTTON_H
#define VOICEINPUTBUTTON_H

#include <QPushButton>

class QTimer;
class VoiceRecorder;
class WhisperTranscriber;

// Bouton « Parler » : un clic enregistre, un second arrête, puis le texte reconnu est signalé.
// Masqué si l'enregistrement n'est pas disponible sur ce système.
class VoiceInputButton : public QPushButton
{
    Q_OBJECT

public:
    explicit VoiceInputButton(QWidget *parent = nullptr);

    // Démarre ou arrête l'enregistrement (clic ou raccourci clavier).
    void toggle();

signals:
    void textReady(const QString &text);
    void failed(const QString &message);

private:
    void stopRecording();
    void reset();

    VoiceRecorder *m_recorder;
    WhisperTranscriber *m_transcriber;
    QTimer *m_limit;
};

#endif // VOICEINPUTBUTTON_H
