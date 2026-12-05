#ifndef ASSISTANTPANEL_H
#define ASSISTANTPANEL_H

#include <QWidget>

#include "assistantengine.h"

class OllamaClient;
class VoiceInputButton;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QVBoxLayout;

// Panneau de discussion visible à côté de toutes les pages. La logique est dans AssistantEngine.
class AssistantPanel : public QWidget
{
    Q_OBJECT

public:
    AssistantPanel(const QString &currentLogin, UserRole currentRole, QWidget *parent = nullptr);

    AssistantEngine *engine() const { return m_engine; }
    void toggleVoice();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void send();
    void setBusy(bool busy);
    void appendChat(const QString &speaker, const QString &text);
    void showConfirmation(const QString &summary);
    void showChoices(const QStringList &labels);
    void clearPrompt();

    AssistantEngine *m_engine;
    OllamaClient *m_client;
    QString m_pendingText;

    QTextBrowser *m_log;
    QFrame *m_prompt;
    QVBoxLayout *m_promptLayout;
    QLineEdit *m_input;
    VoiceInputButton *m_voice;
    QPushButton *m_send;
};

#endif // ASSISTANTPANEL_H
