#ifndef LOGINWINDOW_H
#define LOGINWINDOW_H

#include <QApplication>
#include <QWidget>


#include <QPushButton>
#include <QLineEdit>
#include <QLabel>

class QStackedWidget;

class LoginWindow : public QWidget
{
    Q_OBJECT

public:
    LoginWindow(QWidget *parent = nullptr);

    // Affiche l'écran « Chargement en cours » avec le son d'accueil, puis la page de connexion.
    // Sans cet appel (déconnexion), la fenêtre s'ouvre directement sur la connexion.
    void startLoading();

    /*bool checkLogin();
    bool checkPwd();

    bool isBlocked();
    int checkNbrTentatives();
    void incrNbrTentatives();
    void reinitTentatives();
    bool bloquerLogin();

    bool ouvrirSession();
    bool fermerSession();*/

private slots:
    void onValidClicked();
    void onMotDePasseOublieClicked();
    //void onCloseClicked();


private:
    void setupUi();
    QWidget *createLoadingPage();
    QWidget *createLoginPage();
    void showLoginPage();
    //void setupStateMachine();

    QStackedWidget *pages;
    QWidget *loadingPage;
    QWidget *loginPage;
    class QProgressBar *progressBar;

    QLineEdit *loginEdit;
    QLineEdit *pwdEdit;
    QPushButton *validButton;
    //QPushButton *motDePasseOublieButton;
    QPushButton *closeButton;

    QLabel *lienMotDePasseOublie;



};

#endif // LOGINWINDOW_H
