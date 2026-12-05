#include "assistantpanel.h"

#include "ollamaclient.h"
#include "voiceinputbutton.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {

// Boutons discrets (exemples et choix), distincts des actions principales.
const char *kLightButton = "QPushButton { background-color: #E4EDF7; color: #1F2937; font-weight: 400; "
                           "padding: 5px 8px; text-align: left; } QPushButton:hover { background-color: #CFE0F2; }";

}

AssistantPanel::AssistantPanel(const QString &currentLogin, UserRole currentRole, QWidget *parent)
    : QWidget(parent)
    , m_engine(new AssistantEngine(currentLogin, currentRole, this))
    , m_client(new OllamaClient(this))
{
    setFixedWidth(330);

    QLabel *title = new QLabel("Assistant", this);
    title->setStyleSheet("font-weight: 700; font-size: 13pt;");

    QLabel *note = new QLabel(this);
    note->setWordWrap(true);
    note->setStyleSheet("color: #6B7280; font-size: 8pt;");
    note->setText(m_client->isLocalServer()
                      ? "Écrivez ou parlez (F2). Traitement sur ce poste. Rien n'est enregistré sans votre "
                        "confirmation."
                      : "⚠ Ollama est configuré sur une autre machine : vos messages, noms de patients compris, "
                        "quittent ce poste.");

    m_log = new QTextBrowser(this);

    // Zone de confirmation ou de choix, vide la plupart du temps.
    m_prompt = new QFrame(this);
    m_prompt->setObjectName("assistantPrompt");
    m_prompt->setStyleSheet("QFrame#assistantPrompt { background-color: #FFFFFF; border: 2px solid #3B82C4; "
                            "border-radius: 8px; }");
    m_promptLayout = new QVBoxLayout(m_prompt);
    m_prompt->hide();

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(note);
    layout->addWidget(m_log, 1);
    layout->addWidget(m_prompt);

    // Exemples cliquables : ils remplissent le champ, à compléter avant d'envoyer.
    const QList<QPair<QString, QString>> examples = {
        {"Nouveau patient…", "Nouveau patient "},
        {"Un patient est arrivé…", " est arrivé"},
        {"Prendre un rendez-vous…", "Rendez-vous pour  demain à 10h"},
        {"Qui vient aujourd'hui ?", "Qui vient aujourd'hui ?"}};
    for (const auto &example : examples) {
        QPushButton *button = new QPushButton(example.first, this);
        button->setStyleSheet(kLightButton);
        const QString text = example.second;
        connect(button, &QPushButton::clicked, this, [this, text]() {
            m_input->setText(text);
            m_input->setFocus();
            // Place le curseur à l'endroit à compléter.
            const int gap = text.indexOf("  ");
            m_input->setCursorPosition(text.startsWith(' ') ? 0 : gap >= 0 ? gap + 1 : text.size());
        });
        layout->addWidget(button);
    }

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText("Que voulez-vous faire ?");
    connect(m_input, &QLineEdit::returnPressed, this, &AssistantPanel::send);

    m_voice = new VoiceInputButton(this);
    connect(m_voice, &VoiceInputButton::textReady, this, [this](const QString &text) {
        // Pas d'envoi automatique : on relit, puis Entrée.
        const QString existing = m_input->text().trimmed();
        m_input->setText(existing.isEmpty() ? text : existing + " " + text);
        m_input->setFocus();
    });
    connect(m_voice, &VoiceInputButton::failed, this,
            [this](const QString &message) { appendChat("Assistant", message); });

    m_send = new QPushButton("Envoyer", this);
    connect(m_send, &QPushButton::clicked, this, &AssistantPanel::send);

    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->addWidget(m_voice);
    buttons->addStretch();
    buttons->addWidget(m_send);

    layout->addWidget(m_input);
    layout->addLayout(buttons);

    connect(m_engine, &AssistantEngine::say, this,
            [this](const QString &text) { appendChat("Assistant", text); });
    connect(m_engine, &AssistantEngine::confirmationRequested, this, &AssistantPanel::showConfirmation);
    connect(m_engine, &AssistantEngine::choicesRequested, this, &AssistantPanel::showChoices);
    connect(m_engine, &AssistantEngine::clearPrompt, this, &AssistantPanel::clearPrompt);

    connect(m_client, &OllamaClient::structuredReceived, this, [this](const QJsonObject &intent) {
        setBusy(false);
        m_engine->handleIntent(intent, m_pendingText);
    });
    connect(m_client, &OllamaClient::requestFailed, this, [this](const QString &message) {
        setBusy(false);
        m_input->setText(m_pendingText); // pour réessayer sans retaper
        appendChat("Assistant", message);
    });

    // La première demande n'attend pas le chargement du modèle.
    m_client->preload();

    appendChat("Assistant", "Bonjour. Dites-moi ce que vous voulez faire, ou « aide » pour des exemples.");
}

void AssistantPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_input->setFocus();
}

void AssistantPanel::toggleVoice()
{
    m_voice->toggle();
}

void AssistantPanel::send()
{
    const QString text = m_input->text().simplified();
    if (text.isEmpty() || m_client->isBusy()) {
        return;
    }
    m_input->clear();
    appendChat("Vous", text);

    // Oui, non, numéro, date demandée... : réponse immédiate, sans le modèle.
    if (m_engine->handleReply(text)) {
        return;
    }

    const QJsonObject quick = m_engine->quickIntent(text);
    if (!quick.isEmpty()) {
        m_engine->handleIntent(quick, text);
        return;
    }

    m_pendingText = text;
    setBusy(true);
    m_client->sendStructured(AssistantEngine::systemPrompt(), m_engine->modelInput(text), AssistantEngine::schema());
}

void AssistantPanel::setBusy(bool busy)
{
    m_input->setEnabled(!busy);
    m_send->setEnabled(!busy);
    m_send->setText(busy ? "Réflexion…" : "Envoyer");
    m_prompt->setEnabled(!busy);
    if (!busy) {
        m_input->setFocus();
    }
}

void AssistantPanel::appendChat(const QString &speaker, const QString &text)
{
    m_log->append("<p><b>" + speaker.toHtmlEscaped() + "</b><br>" +
                  text.toHtmlEscaped().replace("\n", "<br>") + "</p>");
}

void AssistantPanel::showConfirmation(const QString &summary)
{
    clearPrompt();

    QLabel *label = new QLabel(summary, m_prompt);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);

    QPushButton *yes = new QPushButton("Confirmer", m_prompt);
    connect(yes, &QPushButton::clicked, m_engine, &AssistantEngine::confirm);
    QPushButton *no = new QPushButton("Annuler", m_prompt);
    no->setStyleSheet(kLightButton);
    connect(no, &QPushButton::clicked, m_engine, &AssistantEngine::cancel);

    QWidget *row = new QWidget(m_prompt);
    row->setObjectName("promptRow");
    row->setStyleSheet("QWidget#promptRow { background: transparent; }");
    QHBoxLayout *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->addWidget(yes);
    rowLayout->addWidget(no);
    rowLayout->addStretch();

    m_promptLayout->addWidget(label);
    m_promptLayout->addWidget(row);
    m_prompt->show();
}

void AssistantPanel::showChoices(const QStringList &labels)
{
    clearPrompt();

    for (int i = 0; i < labels.size(); ++i) {
        QPushButton *button = new QPushButton(QString::number(i + 1) + ". " + labels[i], m_prompt);
        button->setStyleSheet(kLightButton);
        button->setToolTip(labels[i]);
        connect(button, &QPushButton::clicked, m_engine, [this, i]() { m_engine->choose(i); });
        m_promptLayout->addWidget(button);
    }
    m_prompt->show();
}

void AssistantPanel::clearPrompt()
{
    while (QLayoutItem *item = m_promptLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            // Peut être le bouton en cours de clic : destruction différée.
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_prompt->hide();
}
