#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>
#include "account.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

// Schermata iniziale: accesso con account (cassa), creazione account,
// password dimenticata, oppure apertura di uno schermo cucina (senza account).
class LoginDialog : public QDialog {
    Q_OBJECT
public:
    enum Role { Cassa, Cucina };
    explicit LoginDialog(QWidget *parent = nullptr);

    Role getRole() const { return m_role; }
    Session session() const { return m_session; }
    QString kitchenCode() const { return m_kitchenCode; }

private:
    Role m_role = Cassa;
    Session m_session;
    QString m_kitchenCode;

    QStackedWidget *pages = nullptr;
    // accesso
    QLineEdit *emailEdit = nullptr;
    QLineEdit *passwordEdit = nullptr;
    QLabel *loginError = nullptr;
    QPushButton *loginBtn = nullptr;
    // registrazione
    QLineEdit *suName = nullptr;
    QLineEdit *suEmail = nullptr;
    QLineEdit *suPassword = nullptr;
    QLineEdit *suConfirm = nullptr;
    QLabel *signupError = nullptr;
    QPushButton *signupBtn = nullptr;

    QWidget *buildLoginPage();
    QWidget *buildSignupPage();
    void attemptLogin();
    void attemptSignup();
    void forgotPassword();
    void setBusy(bool busy);

    // Dopo l'accesso: sblocca (o crea) la chiave dei dati su questo PC
    bool finishLogin(const QString &uid, const QString &email, const QString &displayName,
                     const QString &password, bool online);
    void showRecoveryCode(const QString &code);
    bool recoverAfterPasswordChange(Account::Local &local, const QString &newPassword, QByteArray *dataKey);
};

#endif
