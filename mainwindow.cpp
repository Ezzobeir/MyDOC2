#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "usermanagerdialog.h"
#include "changepassworddialog.h"
#include "loginwindow.h"
#include "appointmentswidget.h"
#include "assistantpanel.h"
#include "consultationsessiondialog.h"
#include "homewidget.h"
#include "patientfilewidget.h"
#include "consultationwidget.h"
#include "waitingroomwidget.h"

#include <QGuiApplication>
#include <QMenuBar>
#include <QScreen>
#include <QShortcut>
#include <QTimer>
#include <QStatusBar>
#include <QLabel>
#include <QCloseEvent>
#include <QListWidget>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(const QString &currentLogin, UserRole currentRole, int sessionId, QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_currentLogin(currentLogin)
    , m_currentRole(currentRole)
    , m_sessionId(sessionId)
{
    ui->setupUi(this);

    setupNavigation();

    const QString userInfo = "Connecté : " + m_currentLogin + " (" + DatabaseManager::roleDisplayName(m_currentRole) + ")";
    setWindowTitle("MyDoc - " + userInfo);
    statusBar()->addPermanentWidget(new QLabel(userInfo, this));

    QMenu *sessionMenu = menuBar()->addMenu("Session");
    QAction *changePasswordAction = sessionMenu->addAction("Changer le mot de passe");
    connect(changePasswordAction, &QAction::triggered, this, &MainWindow::onChangePasswordClicked);

    sessionMenu->addSeparator();

    QAction *logoutAction = sessionMenu->addAction("Déconnexion");
    connect(logoutAction, &QAction::triggered, this, &MainWindow::onLogoutClicked);

    QMenu *viewMenu = menuBar()->addMenu("Affichage");
    QAction *assistantAction = viewMenu->addAction("Assistant");
    assistantAction->setCheckable(true);
    assistantAction->setChecked(true);
    assistantAction->setShortcut(Qt::Key_F4);
    connect(assistantAction, &QAction::toggled, assistantPanel, &QWidget::setVisible);

    // F2 : parler à l'assistant, depuis n'importe quelle page.
    QShortcut *talkShortcut = new QShortcut(QKeySequence(Qt::Key_F2), this);
    connect(talkShortcut, &QShortcut::activated, this, [this, assistantAction]() {
        assistantAction->setChecked(true);
        assistantPanel->toggleVoice();
    });

    if (m_currentRole == UserRole::MedecinAdmin || m_currentRole == UserRole::AssistantAdmin) {
        QMenu *adminMenu = menuBar()->addMenu("Administration");
        QAction *manageUsersAction = adminMenu->addAction("Gérer les utilisateurs");
        connect(manageUsersAction, &QAction::triggered, this, &MainWindow::onManageUsersClicked);
    }

    // Assez large pour les pages et l'assistant, sans dépasser l'écran.
    const QSize available = QGuiApplication::primaryScreen()->availableGeometry().size();
    resize(qMin(1320, available.width() - 40), qMin(780, available.height() - 60));
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupNavigation()
{
    // L'ordre des entrées du menu doit suivre celui des pages ajoutées à contentStack.
    sidebarMenu = new QListWidget(this);
    sidebarMenu->addItem("Accueil");
    sidebarMenu->addItem("Agenda");
    sidebarMenu->addItem("Fiche patients");
    sidebarMenu->addItem("Salle d'attente");

    const bool isDoctor = (m_currentRole == UserRole::Medecin || m_currentRole == UserRole::MedecinAdmin);
    if (isDoctor) {
        sidebarMenu->addItem("Consultations");
    }

    sidebarMenu->setFixedWidth(160);
    sidebarMenu->setStyleSheet(
        "QListWidget { background-color: #1F2937; color: #E5E7EB; border: none; outline: none; font-size: 10pt; }"
        "QListWidget::item { padding: 14px 16px; }"
        "QListWidget::item:selected { background-color: #3B82C4; color: #FFFFFF; }"
        "QListWidget::item:hover:!selected { background-color: #374151; }");

    contentStack = new QStackedWidget(this);
    assistantPanel = new AssistantPanel(m_currentLogin, m_currentRole, this);
    PatientFileWidget *patientFileWidget = new PatientFileWidget(m_currentLogin, m_currentRole, this);
    WaitingRoomWidget *waitingRoomWidget = new WaitingRoomWidget(m_currentLogin, m_currentRole, this);

    HomeWidget *homeWidget = new HomeWidget(m_currentLogin, m_currentRole, this);
    AppointmentsWidget *appointmentsWidget = new AppointmentsWidget(m_currentLogin, m_currentRole, this);

    contentStack->addWidget(homeWidget);
    contentStack->addWidget(appointmentsWidget);
    contentStack->addWidget(patientFileWidget);
    contentStack->addWidget(waitingRoomWidget);

    connect(homeWidget, &HomeWidget::newAppointmentRequested, this, [this, appointmentsWidget]() {
        sidebarMenu->setCurrentRow(contentStack->indexOf(appointmentsWidget));
        appointmentsWidget->showDate(QDate::currentDate());
    });
    connect(homeWidget, &HomeWidget::patientSearchRequested, this, [this, patientFileWidget]() {
        sidebarMenu->setCurrentRow(contentStack->indexOf(patientFileWidget));
        patientFileWidget->focusSearch();
    });

    connect(patientFileWidget, &PatientFileWidget::addedToWaitingRoom, this,
            [this, waitingRoomWidget](const QDate &date, const QString &doctorLogin) {
                waitingRoomWidget->showWaitingRoom(date, doctorLogin);
                sidebarMenu->setCurrentRow(contentStack->indexOf(waitingRoomWidget));
            });

    ConsultationWidget *consultationWidget = nullptr;
    if (isDoctor) {
        consultationWidget = new ConsultationWidget(m_currentLogin, this);
        contentStack->addWidget(consultationWidget);
    }

    // Ce que l'assistant demande d'afficher.
    AssistantEngine *engine = assistantPanel->engine();
    auto showPage = [this](QWidget *page) { sidebarMenu->setCurrentRow(contentStack->indexOf(page)); };
    connect(engine, &AssistantEngine::dataChanged, this, &MainWindow::refreshCurrentPage);
    connect(engine, &AssistantEngine::pageRequested, this,
            [showPage, homeWidget, appointmentsWidget, patientFileWidget, waitingRoomWidget,
             consultationWidget](AssistantEngine::Page page) {
                switch (page) {
                case AssistantEngine::Page::Home: showPage(homeWidget); break;
                case AssistantEngine::Page::Agenda: showPage(appointmentsWidget); break;
                case AssistantEngine::Page::Patients: showPage(patientFileWidget); break;
                case AssistantEngine::Page::WaitingRoom: showPage(waitingRoomWidget); break;
                case AssistantEngine::Page::Consultations:
                    if (consultationWidget) showPage(consultationWidget);
                    break;
                }
            });
    connect(engine, &AssistantEngine::patientRequested, this, [showPage, patientFileWidget](int patientId) {
        showPage(patientFileWidget);
        patientFileWidget->selectPatient(patientId);
    });
    connect(engine, &AssistantEngine::agendaRequested, this, [showPage, appointmentsWidget](const QDate &date) {
        showPage(appointmentsWidget);
        appointmentsWidget->showDate(date);
    });
    connect(engine, &AssistantEngine::waitingRoomRequested, this,
            [showPage, waitingRoomWidget](const QDate &date, const QString &doctorLogin) {
                showPage(waitingRoomWidget);
                waitingRoomWidget->showWaitingRoom(date, doctorLogin);
            });
    connect(engine, &AssistantEngine::consultationRequested, this,
            [this](const PatientRecord &patient, const QString &doctorLogin) {
                // Après le retour au programme : la fenêtre ne s'ouvre pas au milieu d'un clic sur le panneau.
                QTimer::singleShot(0, this, [this, patient, doctorLogin]() {
                    ConsultationSessionDialog dialog(patient, doctorLogin, this);
                    dialog.exec();
                    refreshCurrentPage();
                });
            });

    connect(sidebarMenu, &QListWidget::currentRowChanged, contentStack, &QStackedWidget::setCurrentIndex);
    sidebarMenu->setCurrentRow(0);

    QWidget *centralContainer = new QWidget(this);
    QHBoxLayout *centralLayout = new QHBoxLayout(centralContainer);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    centralLayout->addWidget(sidebarMenu);
    centralLayout->addWidget(contentStack, 1);
    centralLayout->addWidget(assistantPanel);

    setCentralWidget(centralContainer);
}

void MainWindow::refreshCurrentPage()
{
    // Chaque page relit ses données quand elle réapparaît.
    if (QWidget *page = contentStack->currentWidget()) {
        page->hide();
        page->show();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    DatabaseManager::setConnected(m_currentLogin, false);
    DatabaseManager::closeSession(m_sessionId);
    QMainWindow::closeEvent(event);
}

void MainWindow::onManageUsersClicked()
{
    UserManagerDialog dialog(m_currentLogin, this);
    dialog.exec();
}

void MainWindow::onChangePasswordClicked()
{
    ChangePasswordDialog dialog(m_currentLogin, false, this);
    dialog.exec();
}

void MainWindow::onLogoutClicked()
{
    LoginWindow *loginWindow = new LoginWindow();
    loginWindow->setAttribute(Qt::WA_DeleteOnClose);
    loginWindow->show();

    close();
}

