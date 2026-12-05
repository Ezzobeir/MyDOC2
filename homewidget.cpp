#include "homewidget.h"

#include "consultationsessiondialog.h"
#include "ollamaclient.h"
#include "patientdialog.h"
#include "preconsultationdialog.h"
#include "prescriptionprinter.h"

#include <QApplication>
#include <QDate>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString todayIso()
{
    return QDate::currentDate().toString(Qt::ISODate);
}

// « Dr Nom » : court, pour tenir dans les colonnes.
QString doctorName(const QList<UserRecord> &users, const QString &login)
{
    for (const UserRecord &user : users) {
        if (user.login == login && !user.lastName.trimmed().isEmpty()) {
            return "Dr " + user.lastName.trimmed();
        }
    }
    return "Dr " + login;
}

// Carte « grand nombre + légende » ; renvoie le libellé du nombre pour la mise à jour.
QLabel *addCounterCard(QHBoxLayout *layout, const QString &caption, QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setObjectName("counterCard");
    card->setStyleSheet("QFrame#counterCard { background-color: #FFFFFF; border: 1px solid #D0D7E2; "
                        "border-radius: 8px; }");

    QLabel *number = new QLabel("0", card);
    number->setStyleSheet("font-size: 26pt; font-weight: 700; color: #3B82C4;");
    number->setAlignment(Qt::AlignCenter);

    QLabel *text = new QLabel(caption, card);
    text->setStyleSheet("color: #6B7280;");
    text->setAlignment(Qt::AlignCenter);

    QVBoxLayout *cardLayout = new QVBoxLayout(card);
    cardLayout->addWidget(number);
    cardLayout->addWidget(text);

    layout->addWidget(card, 1);
    return number;
}

QTableWidget *createTable(QWidget *parent)
{
    QTableWidget *table = new QTableWidget(parent);
    table->horizontalHeader()->hide();
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(38);
    table->setShowGrid(false);
    table->setWordWrap(false);
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setFocusPolicy(Qt::NoFocus);
    return table;
}

QLabel *sectionTitle(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    label->setStyleSheet("font-weight: 600; font-size: 11pt;");
    return label;
}

QPushButton *rowButton(const QString &text, QWidget *parent)
{
    QPushButton *button = new QPushButton(text, parent);
    button->setStyleSheet("padding: 3px 12px; margin: 4px 6px;");
    return button;
}

}

HomeWidget::HomeWidget(const QString &currentLogin, UserRole currentRole, QWidget *parent)
    : QWidget(parent), m_currentLogin(currentLogin), m_currentRole(currentRole)
{
    if (isDoctor()) {
        m_visibleDoctorLogins = {m_currentLogin};
    } else {
        const QList<UserRecord> assignedDoctors = DatabaseManager::getAssignedDoctors(m_currentLogin);
        for (const UserRecord &doctor : assignedDoctors) {
            m_visibleDoctorLogins.append(doctor.login);
        }
    }

    m_assistant = new OllamaClient(this);
    connect(m_assistant, &OllamaClient::availabilityChecked, this, [this](bool reachable) {
        m_assistantUnreachable = !reachable;
        updateAlerts();
    });

    setupUi();

    // Les prochains rendez-vous dépendent de l'heure : on actualise régulièrement la page affichée.
    QTimer *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() {
        // Pas pendant qu'une fenêtre est ouverte : cela détruirait le bouton qui l'a ouverte.
        if (isVisible() && !QApplication::activeModalWidget()) {
            refresh();
        }
    });
    timer->start(30000);
}

bool HomeWidget::isDoctor() const
{
    return m_currentRole == UserRole::Medecin || m_currentRole == UserRole::MedecinAdmin;
}

void HomeWidget::setupUi()
{
    greetingLabel = new QLabel(this);
    greetingLabel->setStyleSheet("font-weight: 700; font-size: 16pt;");

    dateLabel = new QLabel(this);
    dateLabel->setStyleSheet("color: #6B7280; font-size: 11pt;");

    QHBoxLayout *headerLayout = new QHBoxLayout;
    headerLayout->addWidget(greetingLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(dateLabel);

    QHBoxLayout *countersLayout = new QHBoxLayout;
    countersLayout->setSpacing(12);
    appointmentCountLabel = addCounterCard(countersLayout, "rendez-vous aujourd'hui", this);
    waitingCountLabel = addCounterCard(countersLayout, "en salle d'attente", this);
    consultationCountLabel = addCounterCard(countersLayout, "consultations terminées", this);

    waitingTable = createTable(this);
    waitingEmptyLabel = new QLabel("La salle d'attente est vide.", this);
    waitingEmptyLabel->setStyleSheet("color: #6B7280;");

    QVBoxLayout *waitingLayout = new QVBoxLayout;
    waitingLayout->addWidget(sectionTitle("Salle d'attente", this));
    waitingLayout->addWidget(waitingEmptyLabel);
    waitingLayout->addWidget(waitingTable, 1);
    waitingLayout->addStretch();

    appointmentsTable = createTable(this);
    appointmentsEmptyLabel = new QLabel("Plus de rendez-vous aujourd'hui.", this);
    appointmentsEmptyLabel->setStyleSheet("color: #6B7280;");

    QVBoxLayout *appointmentsLayout = new QVBoxLayout;
    appointmentsLayout->addWidget(sectionTitle("Prochains rendez-vous", this));
    appointmentsLayout->addWidget(appointmentsEmptyLabel);
    appointmentsLayout->addWidget(appointmentsTable, 1);
    appointmentsLayout->addStretch();

    QHBoxLayout *listsLayout = new QHBoxLayout;
    listsLayout->setSpacing(16);
    listsLayout->addLayout(waitingLayout, 1);
    listsLayout->addLayout(appointmentsLayout, 1);

    QPushButton *newPatientButton = new QPushButton("+ Nouveau patient", this);
    connect(newPatientButton, &QPushButton::clicked, this, &HomeWidget::onNewPatientClicked);
    QPushButton *newAppointmentButton = new QPushButton("+ Rendez-vous", this);
    connect(newAppointmentButton, &QPushButton::clicked, this, &HomeWidget::newAppointmentRequested);
    QPushButton *searchButton = new QPushButton("Chercher un patient", this);
    connect(searchButton, &QPushButton::clicked, this, &HomeWidget::patientSearchRequested);

    QHBoxLayout *actionsLayout = new QHBoxLayout;
    actionsLayout->addWidget(newPatientButton);
    actionsLayout->addWidget(newAppointmentButton);
    actionsLayout->addWidget(searchButton);
    actionsLayout->addStretch();

    alertsLabel = new QLabel(this);
    alertsLabel->setWordWrap(true);
    alertsLabel->setStyleSheet("background-color: #FEF3C7; color: #92400E; border: 1px solid #FCD34D; "
                               "border-radius: 6px; padding: 8px 10px;");
    alertsLabel->hide();

    QVBoxLayout *mainLayout = new QVBoxLayout;
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(14);
    mainLayout->addLayout(headerLayout);
    mainLayout->addLayout(countersLayout);
    mainLayout->addLayout(listsLayout, 1);
    mainLayout->addLayout(actionsLayout);
    mainLayout->addWidget(alertsLabel);

    setLayout(mainLayout);
}

void HomeWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
    m_assistant->checkAvailability();
}

void HomeWidget::refresh()
{
    const QList<UserRecord> users = DatabaseManager::getAllUsers();

    QString name = m_currentLogin;
    for (const UserRecord &user : users) {
        if (user.login == m_currentLogin) {
            const QString preferred = isDoctor() ? user.lastName.trimmed() : user.firstName.trimmed();
            if (!preferred.isEmpty()) {
                name = preferred;
            }
            break;
        }
    }
    greetingLabel->setText(isDoctor() ? "Bonjour Dr " + name : "Bonjour " + name);

    QString date = QLocale(QLocale::French).toString(QDate::currentDate(), "dddd d MMMM yyyy");
    if (!date.isEmpty()) {
        date[0] = date[0].toUpper();
    }
    dateLabel->setText(date);

    refreshWaitingRoom(users);
    refreshAppointments(users);
    consultationCountLabel->setText(
        QString::number(DatabaseManager::countConsultations(todayIso(), m_visibleDoctorLogins)));
    updateAlerts();
}

void HomeWidget::refreshWaitingRoom(const QList<UserRecord> &users)
{
    const bool showDoctor = m_visibleDoctorLogins.size() > 1;
    const int actionColumn = showDoctor ? 2 : 1;

    waitingTable->setRowCount(0);
    waitingTable->setColumnCount(actionColumn + 1);
    waitingTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column <= actionColumn; ++column) {
        waitingTable->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }

    for (const QString &doctorLogin : m_visibleDoctorLogins) {
        const QList<PatientRecord> patients = DatabaseManager::getWaitingRoomPatients(todayIso(), {doctorLogin});
        for (const PatientRecord &patient : patients) {
            const bool prepared = DatabaseManager::getPreConsultation(patient.id, doctorLogin, todayIso()).done;
            const int row = waitingTable->rowCount();
            waitingTable->insertRow(row);

            const QString fullName = patient.firstName + " " + patient.lastName;
            // Même marque que dans la salle d'attente : ✔ = pré-consultation faite.
            QTableWidgetItem *nameItem = new QTableWidgetItem(prepared ? "✔ " + fullName : fullName);
            nameItem->setToolTip(fullName + (prepared ? " — pré-consultation faite" : " — pré-consultation à faire"));
            waitingTable->setItem(row, 0, nameItem);
            if (showDoctor) {
                waitingTable->setItem(row, 1, new QTableWidgetItem(doctorName(users, doctorLogin)));
            }

            if (isDoctor()) {
                QPushButton *button = rowButton("Consulter", waitingTable);
                connect(button, &QPushButton::clicked, this,
                        [this, patient]() { startConsultation(patient); });
                waitingTable->setCellWidget(row, actionColumn, button);
            } else if (!prepared) {
                QPushButton *button = rowButton("Pré-consultation", waitingTable);
                connect(button, &QPushButton::clicked, this,
                        [this, patient, doctorLogin]() { doPreConsultation(patient, doctorLogin); });
                waitingTable->setCellWidget(row, actionColumn, button);
            }
        }
    }

    const int count = waitingTable->rowCount();
    waitingCountLabel->setText(QString::number(count));
    waitingTable->setVisible(count > 0);
    waitingEmptyLabel->setVisible(count == 0);
}

void HomeWidget::refreshAppointments(const QList<UserRecord> &users)
{
    const QList<AppointmentRecord> appointments =
        DatabaseManager::getAppointmentsForDate(todayIso(), m_visibleDoctorLogins);
    appointmentCountLabel->setText(QString::number(appointments.size()));

    const bool showDoctor = m_visibleDoctorLogins.size() > 1;
    appointmentsTable->setRowCount(0);
    appointmentsTable->setColumnCount(showDoctor ? 4 : 3);
    appointmentsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    appointmentsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    appointmentsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    if (showDoctor) {
        appointmentsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    }

    const QTime now = QTime::currentTime();
    for (const AppointmentRecord &appointment : appointments) {
        // Un rendez-vous reste affiché tant qu'il n'est pas terminé.
        const QTime start = QTime::fromString(appointment.startTime, "HH:mm");
        const int endMinute = start.hour() * 60 + start.minute() + appointment.durationMinutes;
        if (start.isValid() && endMinute <= now.hour() * 60 + now.minute()) {
            continue;
        }

        const int row = appointmentsTable->rowCount();
        appointmentsTable->insertRow(row);
        appointmentsTable->setItem(row, 0, new QTableWidgetItem(appointment.startTime));
        appointmentsTable->setItem(row, 1, new QTableWidgetItem(appointment.patientName));
        appointmentsTable->setItem(row, 2, new QTableWidgetItem(appointment.notes.simplified()));
        if (showDoctor) {
            appointmentsTable->setItem(row, 3,
                                       new QTableWidgetItem(doctorName(users, appointment.doctorLogin)));
        }
    }

    const int count = appointmentsTable->rowCount();
    appointmentsTable->setVisible(count > 0);
    appointmentsEmptyLabel->setVisible(count == 0);
}

void HomeWidget::updateAlerts()
{
    QStringList alerts;
    if (m_visibleDoctorLogins.isEmpty()) {
        alerts << "Aucun médecin n'est associé à votre compte. Contactez un administrateur.";
    }
    if (isDoctor() && PrescriptionPrinter::headerIsIncomplete()) {
        alerts << "L'en-tête des ordonnances est incomplet (adresse et téléphone du cabinet à renseigner dans "
                  "cabinet.ini).";
    }
    if (m_assistantUnreachable) {
        alerts << "L'assistant est indisponible : Ollama ne répond pas. Lancez Ollama pour l'utiliser.";
    }

    alertsLabel->setText("⚠ " + alerts.join("\n⚠ "));
    alertsLabel->setVisible(!alerts.isEmpty());
}

void HomeWidget::onNewPatientClicked()
{
    PatientDialog dialog(this);
    dialog.exec();
}

void HomeWidget::startConsultation(const PatientRecord &patient)
{
    ConsultationSessionDialog dialog(patient, m_currentLogin, this);
    dialog.exec();
    refresh();
}

void HomeWidget::doPreConsultation(const PatientRecord &patient, const QString &doctorLogin)
{
    PreConsultationDialog dialog(patient, doctorLogin, QDate::currentDate(), m_currentLogin, this);
    dialog.exec();
    refresh();
}
