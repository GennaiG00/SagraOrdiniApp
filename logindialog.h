#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>
#include "account.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

// Schermata iniziale: accesso a un profilo locale (cassa), creazione di un profilo,
// cambio password, oppure apertura di uno schermo cucina (senza profilo).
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
    QList<Account::Local> m_profiles;
    // accesso
    QComboBox *profileBox = nullptr;
    QLineEdit *passwordEdit = nullptr;
    QLabel *loginError = nullptr;
    // nuovo profilo
    QLineEdit *newName = nullptr;
    QLineEdit *newPassword = nullptr;
    QLineEdit *newConfirm = nullptr;
    QLabel *createError = nullptr;
    QPushButton *backBtn = nullptr;

    QWidget *buildLoginPage();
    QWidget *buildCreatePage();
    void reloadProfiles(const QString &selectUid);
    void attemptLogin();
    void attemptCreate();
    void changePassword();
    void setBusy(bool busy);
    void enter(const Account::Local &profile, const QByteArray &key);
    void showRecoveryCode(const QString &code);
};

#endif
