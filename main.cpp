    #include <QApplication>
#include <QIcon>
#include <memory>
#include "cashwindow.h"
#include "crypto.h"
#include "kitchenwindow.h"
#include "logindialog.h"
#include "theme.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("SagraOrdini");
    QApplication::setApplicationName("SagraOrdini");
    QApplication::setApplicationDisplayName("Sagra Ordini");
    QApplication::setWindowIcon(QIcon(":/resources/icon.png"));
    Theme::apply(app);

    // Ciclo di accesso: "Esci" dalla cassa o dalla cucina riporta qui
    // senza dover riavviare il programma.
    for (;;) {
        LoginDialog login;
        if (login.exec() != QDialog::Accepted) return 0;

        bool backToLogin = false;
        std::unique_ptr<QMainWindow> window;
        if (login.getRole() == LoginDialog::Cucina) {
            auto *kitchen = new KitchenWindow(login.kitchenCode());
            QObject::connect(kitchen, &KitchenWindow::logoutRequested, &app, [&] {
                backToLogin = true;
                QApplication::quit();
            });
            window.reset(kitchen);
        } else {
            DataStore::setKey(login.session().dataKey);   // da qui i dati dell'archivio sono cifrati
            auto *cash = new CashWindow(login.session());
            QObject::connect(cash, &CashWindow::logoutRequested, &app, [&] {
                backToLogin = true;
                QApplication::quit();
            });
            window.reset(cash);
        }

        window->show();
        const int result = app.exec();
        window->hide();
        window.reset();           // chiude rete e porte prima del prossimo accesso
        DataStore::setKey({});    // dimentica la chiave dei dati
        if (!backToLogin) return result;
    }
}
