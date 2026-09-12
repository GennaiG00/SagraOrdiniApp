#include "logindialog.h"
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QMessageBox>

LoginDialog::LoginDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Accedi — Sagra Ordini");
    setFixedSize(320, 160);
    auto *layout = new QFormLayout(this);
    usernameEdit = new QLineEdit(this);
    passwordEdit = new QLineEdit(this);
    passwordEdit->setEchoMode(QLineEdit::Password);
    layout->addRow("Utente:", usernameEdit);
    layout->addRow("Password:", passwordEdit);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &LoginDialog::attemptLogin);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void LoginDialog::attemptLogin() {
    const QString user = usernameEdit->text().trimmed();
    const QString pass = passwordEdit->text();
    if (user == "admin" && pass == "password") {
        m_role = Admin; accept();
    } else if (user == "cassa" && pass == "cassa") {
        m_role = Cassa; accept();
    } else if (user == "cucina" && pass == "cucina") {
        m_role = Cucina; accept();
    } else {
        QMessageBox::warning(this, "Errore Login", "Credenziali errate.");
    }
}