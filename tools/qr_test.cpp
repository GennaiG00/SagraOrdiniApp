// Prova del QR ordini: confronta l'impronta e legge un ordine prodotto dalla pagina web.
// c++ -std=c++17 tools/qr_test.cpp qrorder.cpp third_party/qrcodegen/qrcodegen.cpp -I. + Qt Core/Gui
#include "qrorder.h"
#include <QGuiApplication>
#include <QDebug>
int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QList<Product> menu;
    auto add = [&](const char *a, const QString &n, double p, bool av) { Product x; x.area = a; x.name = n; x.price = p; x.available = av; menu << x; };
    add("Cucina", "Salsiccia alla griglia", 7.5, true);
    add("Cucina", "Patatine", 3.0, true);
    add("Bar", "Birra media", 4.0, true);
    add("Bar", QString::fromUtf8("Vino è ottimo"), 2.5, false);
    qInfo() << "hash" << QrOrder::menuHash(menu);
    QrOrder::Scanned s; QString err;
    const bool ok = QrOrder::parseOrder(argc > 1 ? argv[1] : "", menu, &s, &err);
    qInfo() << "parse" << ok << s.name << s.number << s.items << err;
    qInfo() << "payload len" << QrOrder::menuPayload(menu, "Prova").size();
    QImage img = QrOrder::qrImage("https://example.github.io/sagra/#" + QrOrder::menuPayload(menu, "Prova"), 4, 3);
    qInfo() << "qr" << img.size();
    menu[0].price = 8.0;
    QrOrder::parseOrder(argc > 1 ? argv[1] : "", menu, &s, &err);
    qInfo() << "dopo modifica:" << err.left(40);
    return ok ? 0 : 1;
}
