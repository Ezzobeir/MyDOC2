#ifndef HOMEWIDGET_H
#define HOMEWIDGET_H

#include <QStringList>
#include <QWidget>

#include "databasemanager.h"

class OllamaClient;
class QLabel;
class QTableWidget;

// Page d'accueil : ce qui attend l'utilisateur aujourd'hui (compteurs, salle d'attente, prochains
// rendez-vous, raccourcis). Volontairement sans information médicale détaillée : l'écran peut être vu.
class HomeWidget : public QWidget
{
    Q_OBJECT

public:
    HomeWidget(const QString &currentLogin, UserRole currentRole, QWidget *parent = nullptr);

signals:
    void newAppointmentRequested();
    void patientSearchRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    bool isDoctor() const;
    void setupUi();
    void refresh();
    void refreshWaitingRoom(const QList<UserRecord> &users);
    void refreshAppointments(const QList<UserRecord> &users);
    void updateAlerts();
    void onNewPatientClicked();
    void startConsultation(const PatientRecord &patient);
    void doPreConsultation(const PatientRecord &patient, const QString &doctorLogin);

    QString m_currentLogin;
    UserRole m_currentRole;
    QStringList m_visibleDoctorLogins;

    OllamaClient *m_assistant = nullptr;
    bool m_assistantUnreachable = false;

    QLabel *greetingLabel;
    QLabel *dateLabel;
    QLabel *appointmentCountLabel;
    QLabel *waitingCountLabel;
    QLabel *consultationCountLabel;
    QTableWidget *waitingTable;
    QLabel *waitingEmptyLabel;
    QTableWidget *appointmentsTable;
    QLabel *appointmentsEmptyLabel;
    QLabel *alertsLabel;
};

#endif // HOMEWIDGET_H
