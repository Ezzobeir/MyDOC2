#ifndef ASSISTANTENGINE_H
#define ASSISTANTENGINE_H

#include <QDate>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

#include <functional>

#include "databasemanager.h"

// Exécute les demandes faites à l'assistant. Le modèle de langage ne fait que proposer une intention (JSON) :
// ce moteur la vérifie, cherche lui-même les patients, demande ce qui manque, et n'écrit rien dans la base
// sans confirmation. Il ne contient aucun élément d'interface et se teste sans modèle.
class AssistantEngine : public QObject
{
    Q_OBJECT

public:
    enum class Page { Home, Agenda, Patients, WaitingRoom, Consultations };
    Q_ENUM(Page)

    AssistantEngine(const QString &currentLogin, UserRole currentRole, QObject *parent = nullptr);

    // Schéma JSON et consignes données au modèle.
    static QString systemPrompt();
    static QJsonObject schema();

    // Réponses simples traitées sans le modèle (oui, non, un numéro, la date ou l'heure demandée...).
    // Vrai si le message a été pris en charge.
    bool handleReply(const QString &text);

    // Phrases fréquentes reconnues directement, pour répondre aussitôt et même sans Ollama.
    // Objet vide si le message n'en est pas une : il doit alors passer par le modèle.
    QJsonObject quickIntent(const QString &text) const;

    // Texte à envoyer au modèle : le message, précédé de la demande en cours s'il y en a une.
    QString modelInput(const QString &text) const;

    // intent : réponse du modèle ; text : message d'origine.
    void handleIntent(const QJsonObject &intent, const QString &text);

    void confirm();
    void cancel();
    void choose(int index);

signals:
    void say(const QString &text);
    // Une confirmation (summary non vide) ou une liste de choix est attendue ; clearPrompt la retire.
    void confirmationRequested(const QString &summary);
    void choicesRequested(const QStringList &labels);
    void clearPrompt();

    void dataChanged();
    void pageRequested(AssistantEngine::Page page);
    void patientRequested(int patientId);
    void agendaRequested(const QDate &date);
    void waitingRoomRequested(const QDate &date, const QString &doctorLogin);
    void consultationRequested(const PatientRecord &patient, const QString &doctorLogin);

private:
    // Ce qu'attend la dernière question posée.
    // Details : la réponse attendue passe par le modèle (mesures, rendez-vous à préciser).
    enum class Awaiting { Nothing, Confirmation, Choice, Patient, FirstName, LastName, Sex, Date, Time, Details };

    bool isDoctor() const;
    QString value(const QString &key) const;
    void process();
    void reset();
    // Médecins visibles dont la salle d'attente contient ce patient à cette date.
    QStringList waitingDoctors(int patientId, const QDate &date) const;

    void ask(Awaiting awaiting, const QString &question);
    void askConfirmation(const QString &summary, std::function<void()> action);
    void askChoice(const QString &question, const QStringList &labels, std::function<void(int)> action);
    void finish(const QString &message);

    // Chacune renvoie faux après avoir posé la question nécessaire (ou abandonné la demande).
    bool resolvePatient(PatientRecord &patient);
    bool resolveDoctor(QString &doctorLogin);
    bool resolveDate(QDate &date, bool defaultToday);
    QString doctorLabel(const QString &login) const;

    void createPatient();
    void showPatient();
    void editPatient();
    void addToWaitingRoom();
    void removeFromWaitingRoom();
    void preConsultation();
    void createAppointment();
    void cancelAppointment();
    void listAppointments();
    void listWaitingRoom();
    void startConsultation();
    void openPage();

    QString m_login;
    UserRole m_role;
    QStringList m_doctorLogins;

    QJsonObject m_intent;
    QString m_text;
    int m_patientId = -1;
    QString m_doctorLogin;
    Awaiting m_awaiting = Awaiting::Nothing;
    std::function<void()> m_confirmAction;
    std::function<void(int)> m_choiceAction;
    int m_choiceCount = 0;
};

#endif // ASSISTANTENGINE_H
