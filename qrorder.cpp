#include "qrorder.h"
#include "third_party/qrcodegen/qrcodegen.hpp"

#include <QByteArray>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>

namespace QrOrder {

static const QString Prefix = "SGR1";

QString menuHash(const QList<Product> &menu) {
    QByteArray data;
    for (const auto &p : menu)
        data += (p.area + "|" + p.name + "|" + QString::number(p.price, 'f', 2) + "\n").toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(6));
}

QString menuPayload(const QList<Product> &menu, const QString &title) {
    QJsonArray items;
    for (const auto &p : menu)
        items.append(QJsonArray{p.area, p.name, qRound(p.price * 100) / 100.0, p.available ? 1 : 0});
    const QJsonObject root{{"t", title}, {"h", menuHash(menu)}, {"p", items}};
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    // qCompress = 4 byte di lunghezza + flusso zlib: la pagina web vuole solo lo zlib
    const QByteArray z = qCompress(json, 9).mid(4);
    return QString::fromLatin1(z.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QImage qrImage(const QString &text, int moduleSize, int border) {
    try {
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.toUtf8().constData(), qrcodegen::QrCode::Ecc::LOW);
        const int n = qr.getSize();
        const int side = (n + 2 * border) * moduleSize;
        QImage img(side, side, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter painter(&img);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (qr.getModule(x, y))
                    painter.drawRect((x + border) * moduleSize, (y + border) * moduleSize, moduleSize, moduleSize);
        return img;
    } catch (const std::exception &) {
        return QImage();   // testo troppo lungo per un QR
    }
}

bool looksLikeOrder(const QString &text) {
    return text.trimmed().startsWith(Prefix, Qt::CaseInsensitive);
}

bool parseOrder(const QString &text, const QList<Product> &menu, Scanned *out, QString *error) {
    auto fail = [&](const QString &msg) {
        if (error) *error = msg;
        return false;
    };
    const QString t = text.trimmed();
    if (!looksLikeOrder(t) || t.size() < Prefix.size() + 6 + 2)
        return fail("Questo non è un ordine di Sagra Ordini.");

    const QString hash = t.mid(Prefix.size(), 6).toLower();
    if (hash != menuHash(menu))
        return fail("Il menu è cambiato dopo la creazione del QR dei clienti.\n"
                    "Genera di nuovo il QR (Menu ☰ → QR per i clienti) e fallo riscansionare al cliente.");

    const QByteArray raw = QByteArray::fromHex(t.mid(Prefix.size() + 6).toLatin1());
    const QStringList parts = QString::fromUtf8(raw).split('\n');
    if (parts.size() != 3) return fail("QR non leggibile: fallo mostrare di nuovo al cliente.");

    Scanned s;
    s.name = parts[0].trimmed().left(40);
    s.number = parts[1].trimmed().left(20);
    for (const QString &item : parts[2].split(',', Qt::SkipEmptyParts)) {
        const QStringList xy = item.split('x');
        bool ok1 = false, ok2 = false;
        const int idx = xy.value(0).toInt(&ok1);
        const int qty = xy.value(1).toInt(&ok2);
        if (xy.size() != 2 || !ok1 || !ok2 || idx < 0 || idx >= menu.size() || qty < 1 || qty > 99)
            return fail("QR non valido: fallo mostrare di nuovo al cliente.");
        s.items.append({idx, qty});
    }
    if (s.items.isEmpty()) return fail("L'ordine è vuoto.");
    if (out) *out = s;
    return true;
}

} // namespace QrOrder
