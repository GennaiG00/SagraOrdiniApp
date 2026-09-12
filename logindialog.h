#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H
#include <QDialog>
#include <QLineEdit>

class LoginDialog : public QDialog {
    Q_OBJECT
public:
    enum Role { Admin, Cassa, Cucina };
    explicit LoginDialog(QWidget *parent = nullptr);
    Role getRole() const { return m_role; }

private slots:
    void attemptLogin();

private:
    QLineEdit *usernameEdit;
    QLineEdit *passwordEdit;
    Role m_role = Cassa;
};
#endif