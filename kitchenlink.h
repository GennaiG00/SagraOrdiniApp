#ifndef KITCHENLINK_H
#define KITCHENLINK_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>

// Collegamento cifrato cassa ↔ cucina. Il codice cucina non viaggia mai sulla rete:
//  1. la cassa manda una sfida  {"type":"challenge","salt":…,"nonce":…}
//  2. la cucina risponde        {"type":"hello","nonce":…,"proof":…}      (dimostra di sapere il codice)
//  3. la cassa conferma         {"type":"welcome","proof":…}              (anche lei dimostra di saperlo)
//  4. da qui ogni riga è cifrata e autenticata, con chiavi nuove a ogni collegamento
namespace KitchenLink {

constexpr int CodeLength = 10;              // 32^10 combinazioni: non si indovina per tentativi
constexpr int MaxHandshakeLine = 4096;      // chi non ha ancora dato il codice può mandare solo righe corte
constexpr int MaxKitchenLine = 256 * 1024;  // messaggi della cucina (spunte, esauriti)
constexpr int MaxCashLine = 32 * 1024 * 1024;   // fotografia completa degli ordini

QString newCode();
QString normalizeCode(const QString &code);   // maiuscolo, senza trattini e spazi
QString displayCode(const QString &code);     // ABCDE-FGHJK

QByteArray masterKey(const QString &code, const QByteArray &salt);   // lenta apposta (PBKDF2)
QString proof(const QByteArray &master, const char *role, const QString &cashNonce, const QString &kitchenNonce);

class Channel {
public:
    Channel() = default;
    Channel(const QByteArray &master, const QString &cashNonce, const QString &kitchenNonce, bool isCash);

    bool isValid() const { return !m_sendKey.isEmpty(); }
    QByteArray wrap(const QByteArray &json);              // riga pronta da inviare
    bool unwrap(const QByteArray &line, QJsonObject *message);   // false = alterata, ripetuta o fuori ordine

private:
    QByteArray m_sendKey, m_recvKey;
    quint64 m_sendSeq = 0, m_recvSeq = 0;
};

} // namespace KitchenLink

#endif // KITCHENLINK_H
