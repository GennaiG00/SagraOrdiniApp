#include "product.h"
#include "theme.h"

#include <QHash>
#include <QJsonArray>
#include <QLocale>
#include <QMessageAuthenticationCode>

QString Net::proof(const QString &code, const QString &nonce) {
    const QByteArray key = code.trimmed().toUpper().toUtf8();
    return QString::fromLatin1(
        QMessageAuthenticationCode::hash(nonce.toUtf8(), key, QCryptographicHash::Sha256).toHex());
}

// ---------------------------------------------------------------------------
// Order
// ---------------------------------------------------------------------------
double Order::subtotal() const {
    double t = 0.0;
    for (const auto &l : lines) t += l.total();
    return t;
}

double Order::total() const {
    return qMax(0.0, subtotal() - discount);
}

int Order::itemCount() const {
    int n = 0;
    for (const auto &l : lines) n += l.qty;
    return n;
}

QStringList Order::areas() const {
    QStringList result;
    for (const auto &l : lines)
        if (!result.contains(l.area)) result << l.area;
    return result;
}

bool Order::hasArea(const QString &area) const {
    if (area.isEmpty()) return !lines.isEmpty();
    for (const auto &l : lines)
        if (l.area == area) return true;
    return false;
}

bool Order::isAreaDone(const QString &area) const {
    bool any = false;
    for (const auto &l : lines) {
        if (!area.isEmpty() && l.area != area) continue;
        any = true;
        if (!l.isDone()) return false;
    }
    return any;
}

bool Order::anyDone() const {
    for (const auto &l : lines)
        if (l.done > 0) return true;
    return false;
}

// ---------------------------------------------------------------------------
// Model
// ---------------------------------------------------------------------------
namespace Model {

QJsonObject meatToJson(const QMap<QString, int> &meat) {
    QJsonObject o;
    for (auto it = meat.cbegin(); it != meat.cend(); ++it) o[it.key()] = it.value();
    return o;
}

QMap<QString, int> meatFromJson(const QJsonValue &value) {
    QMap<QString, int> meat;
    const QJsonObject o = value.toObject();
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.value().toInt() > 0) meat[it.key()] = it.value().toInt();
    return meat;
}

QString meatToText(const QMap<QString, int> &meat) {
    QStringList parts;
    for (auto it = meat.cbegin(); it != meat.cend(); ++it)
        parts << QString("%1=%2").arg(it.key()).arg(it.value());
    return parts.join(", ");
}

QMap<QString, int> meatFromText(const QString &text) {
    QMap<QString, int> meat;
    for (const QString &part : text.split(',', Qt::SkipEmptyParts)) {
        const auto pair = part.split('=', Qt::SkipEmptyParts);
        if (pair.size() == 2 && pair[1].trimmed().toInt() > 0)
            meat[pair[0].trimmed()] = pair[1].trimmed().toInt();
    }
    return meat;
}

QJsonObject productToJson(const Product &p) {
    return {{"name", p.name}, {"price", p.price}, {"area", p.area}, {"meat", meatToJson(p.meat)},
            {"available", p.available}};
}

Product productFromJson(const QJsonObject &o) {
    Product p;
    p.name = o["name"].toString();
    p.price = o["price"].toDouble();
    p.area = o["area"].toString();
    p.meat = meatFromJson(o["meat"]);
    p.available = o["available"].toBool(true);
    return p;
}

OrderLine lineFromProduct(const Product &p, int qty) {
    OrderLine l;
    l.name = p.name;
    l.price = p.price;
    l.area = p.area;
    l.meat = p.meat;
    l.qty = qty;
    return l;
}

static QJsonObject lineToJson(const OrderLine &l) {
    return {{"name", l.name}, {"price", l.price}, {"area", l.area},
            {"meat", meatToJson(l.meat)}, {"qty", l.qty}, {"done", l.done}};
}

static OrderLine lineFromJson(const QJsonObject &o) {
    OrderLine l;
    l.name = o["name"].toString();
    l.price = o["price"].toDouble();
    l.area = o["area"].toString();
    l.meat = meatFromJson(o["meat"]);
    l.qty = qMax(1, o["qty"].toInt(1));
    l.done = qBound(0, o["done"].toInt(0), l.qty);
    return l;
}

QJsonObject orderToJson(const Order &o) {
    QJsonArray lines;
    for (const auto &l : o.lines) lines.append(lineToJson(l));
    QJsonObject j{{"number", o.number}, {"state", o.state}, {"note", o.note}, {"lines", lines}};
    if (o.created.isValid()) j["created"] = o.created.toString(Qt::ISODate);
    if (o.discount > 0) {
        j["discount"] = o.discount;
        j["discountLabel"] = o.discountLabel;
    }
    return j;
}

Order orderFromJson(const QJsonObject &j) {
    Order o;
    o.number = j["number"].toInt();
    const QString state = j["state"].toString();
    o.state = (state == "delivered" || state == "cancelled") ? state : QString("open");
    o.note = j["note"].toString();
    o.created = QDateTime::fromString(j["created"].toString(), Qt::ISODate);
    o.discount = qMax(0.0, j["discount"].toDouble());
    o.discountLabel = j["discountLabel"].toString();

    if (j.contains("lines")) {
        for (const auto &v : j["lines"].toArray()) o.lines.append(lineFromJson(v.toObject()));
    } else {
        // Vecchio formato: un elemento per piatto, senza quantità né prezzo
        for (const auto &v : j["items"].toArray()) {
            const auto item = v.toObject();
            OrderLine l;
            l.name = item["name"].toString();
            l.area = item["area"].toString();
            l.price = item["price"].toDouble();
            l.meat = meatFromJson(item["meat"]);
            o.lines.append(l);
        }
    }
    return o;
}

bool applyKitchenOp(QList<Order> &orders, const QJsonObject &op) {
    const QString type = op["type"].toString();
    const int number = op["number"].toInt();
    for (auto &o : orders) {
        if (o.number != number) continue;

        if (type == "line") {
            const int i = op["line"].toInt(-1);
            if (i < 0 || i >= o.lines.size()) return false;
            auto &l = o.lines[i];
            const int newDone = op["done"].toBool() ? l.qty : 0;
            if (l.done == newDone) return false;
            l.done = newDone;
            return true;
        }
        if (type == "area") {
            const QString area = op["area"].toString();
            const bool done = op["done"].toBool();
            bool changed = false;
            for (auto &l : o.lines) {
                if (!area.isEmpty() && l.area != area) continue;
                const int newDone = done ? l.qty : 0;
                if (l.done != newDone) { l.done = newDone; changed = true; }
            }
            return changed;
        }
        if (type == "state") {   // compatibilità con la vecchia cucina
            o.state = op["state"].toString("open");
            return true;
        }
        return false;
    }
    return false;
}

QString euro(double value) {
    static const QLocale it(QLocale::Italian, QLocale::Italy);
    return QString("€ ") + it.toString(value, 'f', 2);
}

QColor areaColor(const QString &area) {
    static const QHash<QString, QString> known{
        {"cucina", "#E07A1F"},  {"primi", "#E07A1F"},   {"griglia", "#C0392B"},
        {"brace", "#C0392B"},   {"secondi", "#C0392B"}, {"bar", "#2F6DB5"},
        {"bevande", "#2F6DB5"}, {"bibite", "#2F6DB5"},  {"vino", "#7B2D4F"},
        {"dolci", "#A0558E"},   {"fritti", "#C9970C"},  {"friggitoria", "#C9970C"},
        {"pizza", "#8E5A2B"},   {"pizzeria", "#8E5A2B"}, {"contorni", "#4E8B3A"}};
    const QString key = area.trimmed().toLower();
    if (known.contains(key)) return QColor(known.value(key));

    // Colore stabile (uguale su tutti i PC) per aree non previste
    static const char *palette[] = {"#16A085", "#8E44AD", "#D35400", "#2C7A7B",
                                    "#B7950B", "#6D4C41", "#3949AB", "#AD1457"};
    uint h = 0;
    for (const QChar c : key) h = h * 31u + c.unicode();
    return QColor(palette[h % 8]);
}

QString statusText(const Order &o) {
    if (o.state == "cancelled") return "Annullato";
    if (o.state == "delivered") return "Consegnato";
    if (o.isAllDone()) return "Pronto";
    if (o.anyDone()) return "In preparazione";
    return "In attesa";
}

QColor statusColor(const Order &o) {
    if (o.state == "cancelled") return Theme::color("danger");
    if (o.state == "delivered") return Theme::color("text3");
    if (o.isAllDone()) return Theme::color("ok");
    if (o.anyDone()) return Theme::color("warn");
    return Theme::color("text2");
}

QString lineSummary(const Order &o) {
    QStringList parts;
    for (const auto &l : o.lines) parts << QString("%1× %2").arg(l.qty).arg(l.name);
    return parts.join(", ");
}

} // namespace Model
