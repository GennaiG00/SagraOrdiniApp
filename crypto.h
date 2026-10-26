#ifndef CRYPTO_H
#define CRYPTO_H

#include <QByteArray>
#include <QString>

// Cifratura autenticata dei file dati:
//   formato = "SGR1" | nonce (16 byte) | testo cifrato AES-256-CTR | HMAC-SHA256 (32 byte)
// Le chiavi di cifratura e di autenticazione sono derivate dalla chiave dati con HMAC.
namespace Crypto {

QByteArray randomBytes(int count);

// Chiave da password (PBKDF2-HMAC-SHA256)
QByteArray deriveKey(const QString &password, const QByteArray &salt, int iterations = 120000);

QByteArray seal(const QByteArray &key32, const QByteArray &plain);
bool open(const QByteArray &key32, const QByteArray &sealed, QByteArray *plain);
bool isSealed(const QByteArray &data);

} // namespace Crypto

// Lettura/scrittura dei file nella cartella nascosta .data dell'archivio.
// Con una chiave impostata (utente collegato) i file vengono scritti cifrati;
// i vecchi file in chiaro vengono ancora letti e saranno cifrati al primo salvataggio.
namespace DataStore {

void setKey(const QByteArray &key32);   // vuota = nessuna cifratura
bool hasKey();

bool write(const QString &path, const QByteArray &plain);

enum class ReadStatus { Ok, Missing, Locked };   // Locked = cifrato con un'altra chiave o danneggiato
QByteArray read(const QString &path, ReadStatus *status = nullptr);

} // namespace DataStore

#endif // CRYPTO_H
