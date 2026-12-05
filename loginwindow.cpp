#include "loginwindow.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QDebug>
#include <QApplication>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QProgressBar>
#include <QStackedWidget>
#include <QVariantAnimation>

#include "databasemanager.h"
#include "mainwindow.h"
#include "changepassworddialog.h"
#include "emailservice.h"
#include "cabinetconfig.h"
#include "startupsound.h"

namespace {

const char *kAppVersion = "1.0";
const int kLoadingDurationMs = 2200;
const QSize kLogoMaxSize(280, 120);

// Logo provisoire : croix médicale blanche sur fond bleu, utilisé tant qu'aucune image n'est configurée.
QPixmap defaultLogo(qreal pixelRatio)
{
    QPixmap pixmap(QSize(96, 96) * pixelRatio);
    pixmap.setDevicePixelRatio(pixelRatio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#3B82C4"));
    painter.drawRoundedRect(QRectF(0, 0, 96, 96), 22, 22);
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(QRectF(38, 20, 20, 56), 5, 5);
    painter.drawRoundedRect(QRectF(20, 38, 56, 20), 5, 5);
    return pixmap;
}

// Logo du cabinet (Cabinet/Logo : chemin absolu, ou relatif au dossier de cabinet.ini).
QPixmap cabinetLogo(qreal pixelRatio)
{
    QString path = CabinetConfig::value("Cabinet/Logo");
    if (!path.isEmpty()) {
        if (QFileInfo(path).isRelative()) {
            path = QFileInfo(CabinetConfig::path()).dir().filePath(path);
        }
        const QPixmap image(path);
        if (!image.isNull()) {
            QPixmap scaled =
                image.scaled(kLogoMaxSize * pixelRatio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            scaled.setDevicePixelRatio(pixelRatio);
            return scaled;
        }
    }
    return defaultLogo(pixelRatio);
}

QString footerText()
{
    QStringList contact;
    const QString address = CabinetConfig::value("Cabinet/Adresse");
    const QString city = CabinetConfig::value("Cabinet/Ville");
    const QString phone = CabinetConfig::value("Cabinet/Telephone");
    if (!address.isEmpty()) {
        contact << address;
    }
    if (!city.isEmpty()) {
        contact << city;
    }
    if (!phone.isEmpty()) {
        contact << "Tél. " + phone;
    }

    QStringList lines;
    if (!contact.isEmpty()) {
        lines << contact.join(" · ");
    }
    lines << "Données de santé confidentielles — accès réservé au personnel autorisé";
    lines << QString("MyDoc ") + kAppVersion;
    return lines.join("\n");
}

}

LoginWindow::LoginWindow(QWidget *parent) : QWidget(parent) {
   setupUi();

}

void LoginWindow::setupUi() {
    setWindowTitle("MyDoc");
    setFixedSize(440, 540);

    QLabel *logoLabel = new QLabel(this);
    logoLabel->setAlignment(Qt::AlignCenter);
    logoLabel->setPixmap(cabinetLogo(devicePixelRatioF()));

    const QString cabinetName = CabinetConfig::value("Cabinet/Nom");
    QLabel *titleLabel = new QLabel(cabinetName.isEmpty() ? "MyDoc — Cabinet médical" : cabinetName, this);
    titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setWordWrap(true);
    titleLabel->setStyleSheet("font-size: 15pt; font-weight: 600; color: #285A8A;");

    loadingPage = createLoadingPage();
    loginPage = createLoginPage();
    pages = new QStackedWidget(this);
    pages->addWidget(loadingPage);
    pages->addWidget(loginPage);

    QFrame *separator = new QFrame(this);
    separator->setFixedHeight(1);
    separator->setStyleSheet("background-color: #D0D7E2;");

    QLabel *footerLabel = new QLabel(footerText(), this);
    footerLabel->setTextFormat(Qt::PlainText);
    footerLabel->setAlignment(Qt::AlignCenter);
    footerLabel->setWordWrap(true);
    footerLabel->setStyleSheet("color: #6B7280; font-size: 8pt;");

    QVBoxLayout *layout = new QVBoxLayout;
    layout->setContentsMargins(28, 24, 28, 14);
    layout->setSpacing(12);
    layout->addWidget(logoLabel);
    layout->addWidget(titleLabel);
    layout->addWidget(pages, 1);
    layout->addWidget(separator);
    layout->addWidget(footerLabel);

    setLayout(layout);
    showLoginPage();
}

QWidget *LoginWindow::createLoadingPage()
{
    QWidget *page = new QWidget(this);

    QLabel *messageLabel = new QLabel("Chargement en cours…", page);
    messageLabel->setAlignment(Qt::AlignCenter);

    progressBar = new QProgressBar(page);
    progressBar->setRange(0, 100);
    progressBar->setTextVisible(false);
    progressBar->setFixedHeight(8);
    progressBar->setStyleSheet(
        "QProgressBar { background-color: #E2E8F0; border: none; border-radius: 4px; }"
        "QProgressBar::chunk { background-color: #3B82C4; border-radius: 4px; }");

    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->addStretch();
    layout->addWidget(messageLabel);
    layout->addWidget(progressBar);
    layout->addStretch();
    return page;
}

void LoginWindow::startLoading()
{
    pages->setCurrentWidget(loadingPage);
    StartupSound::play();

    QVariantAnimation *animation = new QVariantAnimation(this);
    animation->setStartValue(0);
    animation->setEndValue(100);
    animation->setDuration(kLoadingDurationMs);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { progressBar->setValue(value.toInt()); });
    connect(animation, &QVariantAnimation::finished, this, &LoginWindow::showLoginPage);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void LoginWindow::showLoginPage()
{
    pages->setCurrentWidget(loginPage);
    loginEdit->setFocus();
}

QWidget *LoginWindow::createLoginPage()
{
    QWidget *page = new QWidget(this);

    loginEdit = new QLineEdit(this);
    pwdEdit = new QLineEdit(this);
    pwdEdit->setEchoMode(QLineEdit::Password);


    validButton = new QPushButton("Se connecter", this);
    validButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    //motDePasseOublieButton = new QPushButton("Mot de passe oublié ?", this);
    closeButton = new QPushButton("Fermer", this);
    closeButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    lienMotDePasseOublie = new QLabel(this);

    lienMotDePasseOublie->setText("<a href='#'>Mot de passe oublié ?</a>");
    lienMotDePasseOublie->setTextFormat(Qt::RichText);
    lienMotDePasseOublie->setTextInteractionFlags(Qt::TextBrowserInteraction);
    lienMotDePasseOublie->setOpenExternalLinks(false); // important: on veut gérer le clic nous-mêmes

    connect(closeButton, SIGNAL(clicked()), qApp, SLOT(quit()));

    connect(validButton, SIGNAL(clicked()), this, SLOT(onValidClicked()));

    connect(lienMotDePasseOublie, &QLabel::linkActivated, this, [this]() { onMotDePasseOublieClicked(); });

    //QLabel *linkLabel = new QLabel(this);



    QFormLayout *formLayout = new QFormLayout;
    formLayout->addRow("Login :", loginEdit);
    formLayout->addRow("Mot de passe :", pwdEdit);

    // Entrée dans l'un des deux champs valide la connexion.
    connect(loginEdit, &QLineEdit::returnPressed, this, &LoginWindow::onValidClicked);
    connect(pwdEdit, &QLineEdit::returnPressed, this, &LoginWindow::onValidClicked);

    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addStretch();
    layout->addLayout(formLayout);

    layout->addWidget(lienMotDePasseOublie);

    QHBoxLayout *buttonLayout = new QHBoxLayout;
    buttonLayout->addStretch();
    buttonLayout->addWidget(validButton);
    buttonLayout->addWidget(closeButton);
    buttonLayout->addStretch();
    layout->addSpacing(8);
    layout->addLayout(buttonLayout);
    layout->addStretch();

    return page;

    //QWidget::connect(fermerButton, SIGNAL(clicked()), qApp, SLOT(quit()));
    //QWidget::connect(fermerButton, SIGNAL(clicked()), qApp, SLOT( this->onFermerClicked() ) );
    //this->setupStateMachine();
}

void LoginWindow::onValidClicked()
{
    const QString login = loginEdit->text();
    const QString password = pwdEdit->text();

    if (login.isEmpty() || password.isEmpty()) {
        QMessageBox::warning(this, "Connexion", "Veuillez renseigner le login et le mot de passe.");
        return;
    }

    if (!DatabaseManager::checkCredentials(login, password)) {
        QMessageBox::warning(this, "Connexion", "Login ou mot de passe incorrect.");
        return;
    }

    DatabaseManager::recordLogin(login);

    if (DatabaseManager::mustChangePassword(login)) {
        ChangePasswordDialog changePasswordDialog(login, true, this);
        if (changePasswordDialog.exec() != QDialog::Accepted) {
            QMessageBox::warning(this, "Connexion", "Vous devez changer votre mot de passe pour continuer.");
            return;
        }
    }

    const int sessionId = DatabaseManager::openSession(login);

    MainWindow *mainWindow = new MainWindow(login, DatabaseManager::getUserRole(login), sessionId);
    mainWindow->setAttribute(Qt::WA_DeleteOnClose);
    mainWindow->show();

    close();
}
void LoginWindow::onMotDePasseOublieClicked()
{
    const QString login = loginEdit->text().trimmed();
    if (login.isEmpty()) {
        QMessageBox::information(this, "Mot de passe oublié",
                                  "Veuillez saisir votre login dans le champ ci-dessus, puis cliquer à nouveau sur ce lien.");
        return;
    }

    const QString email = DatabaseManager::getEmail(login);
    if (email.trimmed().isEmpty()) {
        QMessageBox::warning(this, "Mot de passe oublié",
                              "Aucune adresse email n'est associée à ce compte. Contactez un administrateur.");
        return;
    }

    QString newPassword;
    QString errorMessage;
    if (!DatabaseManager::resetPassword(login, newPassword, errorMessage)) {
        QMessageBox::warning(this, "Mot de passe oublié", errorMessage);
        return;
    }

    const QString subject = "MyDoc - Réinitialisation de votre mot de passe";
    const QString body = "Bonjour,\n\nVotre mot de passe a été réinitialisé.\n\n"
                          "Nouveau mot de passe temporaire : " + newPassword +
                          "\n\nVous devrez le changer dès votre prochaine connexion.\n\nMyDoc - Cabinet médical";

    QString emailError;
    if (!EmailService::sendEmail(email, subject, body, emailError)) {
        QMessageBox::warning(this, "Mot de passe oublié",
                              "Le mot de passe a été réinitialisé mais l'email n'a pas pu être envoyé :\n" +
                              emailError + "\n\nMot de passe temporaire (à communiquer manuellement) : " + newPassword);
        return;
    }

    QMessageBox::information(this, "Mot de passe oublié",
                              "Un email contenant votre nouveau mot de passe a été envoyé à " + email + ".");
}
