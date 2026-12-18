#ifndef PRODUCT_H
#define PRODUCT_H

#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// Parametri di rete condivisi da Cassa e Cucina
// ---------------------------------------------------------------------------
namespace Net {
constexpr quint16 TcpPort = 45454;        // la cassa ascolta qui
constexpr quint16 DiscoveryPort = 45455;  // la cassa annuncia la sua presenza (UDP)
constexpr int PingIntervalMs = 2000;      // battito cardiaco in entrambe le direzioni
constexpr int DeadAfterMs = 7000;         // senza dati per così tanto → riconnessione

// Il codice cucina non viaggia mai sulla rete: la cassa manda un numero casuale (nonce)
// e la cucina risponde con HMAC-SHA256(codice, nonce).
QString proof(const QString &code, const QString &nonce);
}

// Chiavi QSettings condivise
namespace AppInfo {
inline const char *Org = "SagraOrdini";
inline const char *App = "App";
}

// ---------------------------------------------------------------------------
// Modello dati
// ---------------------------------------------------------------------------

// Un piatto del menu
struct Product {
    QString name;
    double price = 0.0;
    QString area;               // scheda in cassa e postazione in cucina (Cucina, Griglia, Bar, ...)
    QMap<QString, int> meat;    // facoltativo: pezzi di carne per porzione (es. Salsicce=2)
    bool available = true;      // false = esaurito (la cassa non lo può vendere)
};

// Una riga di un ordine: un piatto con quantità e stato di preparazione
struct OrderLine {
    QString name;
    double price = 0.0;
    QString area;
    QMap<QString, int> meat;
    int qty = 1;
    int done = 0;               // quante porzioni sono già state spuntate in cucina

    bool isDone() const { return done >= qty; }
    int remaining() const { return qMax(0, qty - done); }
    double total() const { return price * qty; }
};

struct Order {
    int number = 0;
    QString state = "open";     // open | delivered | cancelled
    QDateTime created;
    QString note;               // nota libera o numero tavolo
    QList<OrderLine> lines;
    double discount = 0.0;      // sconto in euro applicato in cassa (0 = nessuno)
    QString discountLabel;      // es. "Sconto 10%" o "Sconto 5,00 €"

    double subtotal() const;    // somma delle righe, prima dello sconto
    double total() const;       // da pagare: subtotale meno sconto
    int itemCount() const;
    QStringList areas() const;
    bool hasArea(const QString &area) const;          // area vuota = qualsiasi
    bool isAreaDone(const QString &area) const;       // area vuota = tutto l'ordine
    bool isAllDone() const { return isAreaDone(QString()); }
    bool anyDone() const;
    bool isOpen() const { return state == "open"; }
};

// ---------------------------------------------------------------------------
// Funzioni di supporto (serializzazione, formattazione, colori)
// ---------------------------------------------------------------------------
namespace Model {
QJsonObject meatToJson(const QMap<QString, int> &meat);
QMap<QString, int> meatFromJson(const QJsonValue &value);
QString meatToText(const QMap<QString, int> &meat);
QMap<QString, int> meatFromText(const QString &text);

QJsonObject productToJson(const Product &p);
Product productFromJson(const QJsonObject &o);
OrderLine lineFromProduct(const Product &p, int qty = 1);

QJsonObject orderToJson(const Order &o);
Order orderFromJson(const QJsonObject &o);   // legge anche il vecchio formato con "items"

// Applica un'azione inviata dalla cucina ("line" / "area" / "state").
// Restituisce true se qualcosa è cambiato.
bool applyKitchenOp(QList<Order> &orders, const QJsonObject &op);

QString euro(double value);
QColor areaColor(const QString &area);
QString statusText(const Order &o);
QColor statusColor(const Order &o);
QString lineSummary(const Order &o);
}

#endif // PRODUCT_H
