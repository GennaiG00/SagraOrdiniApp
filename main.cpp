#include <QApplication>
#include "logindialog.h"
#include "cashwindow.h"
#include "kitchenwindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    LoginDialog login;
    if (login.exec() == QDialog::Accepted) {
        if (login.getRole() == LoginDialog::Cucina) {
            KitchenWindow w;
            w.show();
            return app.exec();
        } else {
            bool isAdmin = (login.getRole() == LoginDialog::Admin);
            CashWindow w(isAdmin);
            w.show();
            return app.exec();
        }
    }
    return 0;
}