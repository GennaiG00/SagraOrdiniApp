#ifndef QRORDER_H
#define QRORDER_H

#include <QImage>
#include <QList>
#include <QPair>
#include <QString>

#include "product.h"

// Ordini dai clienti tramite QR (nessun server):
//  1. la cassa disegna un QR che apre la pagina web (webapp/index.html) con il menu dentro l'indirizzo;
//  2. il cliente compila nome, numero e piatti, e la pagina mostra un QR con l'ordine;
//  3. in cassa il lettore USB legge quel QR e il carrello si riempie.
// Il QR dell'ordine usa solo lettere e numeri: i lettori USB sbagliano i simboli con le tastiere italiane.
namespace QrOrder {

QString menuHash(const QList<Product> &menu);                         // 6 caratteri: cambia se cambia il menu
QString menuPayload(const QList<Product> &menu, const QString &title);   // base64url(zlib(json)) per l'indirizzo

// Disegna un QR (testo → immagine). Null se il testo è troppo lungo.
QImage qrImage(const QString &text, int moduleSize, int border);

struct Scanned {
    QString name;
    QString number;
    QList<QPair<int, int>> items;   // (posizione nel menu, quantità)
};

bool looksLikeOrder(const QString &text);
bool parseOrder(const QString &text, const QList<Product> &menu, Scanned *out, QString *error);

} // namespace QrOrder

#endif // QRORDER_H
