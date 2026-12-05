#ifndef WHISPERTRANSCRIBER_H
#define WHISPERTRANSCRIBER_H

#include <QObject>
#include <QString>

class QProcess;
class QTimer;

// Transcription d'un fichier audio en texte avec whisper.cpp, entièrement en local.
// Le fichier audio confié à transcribe() est effacé dès la fin du traitement.
//
// Configuration : fichier whisper.ini à côté de cabinet.db
//   [Whisper]
//   Programme=C:/chemin/whisper-cli.exe
//   Modele=C:/chemin/ggml-small-q5_1.bin
// À défaut, les deux fichiers sont cherchés dans le sous-dossier "whisper" à côté de MyDoc.exe.
class WhisperTranscriber : public QObject
{
    Q_OBJECT

public:
    explicit WhisperTranscriber(QObject *parent = nullptr);
    ~WhisperTranscriber() override;

    static QString configPath();

    // Chaîne vide si tout est prêt, sinon l'explication de ce qui manque.
    QString configurationProblem() const;

    bool isBusy() const { return m_process != nullptr; }

    void transcribe(const QString &wavPath);

signals:
    void transcribed(const QString &text);
    void failed(const QString &message);

private:
    QString programPath() const;
    QString modelPath() const;
    void finish(const QString &text, const QString &errorMessage);

    QProcess *m_process = nullptr;
    QTimer *m_timeout;
    QString m_wavPath;
};

#endif // WHISPERTRANSCRIBER_H
