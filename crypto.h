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
bool equal(const QByteArray &a, const QByteArray &b);   // confronto a tempo costante

// Protegge un piccolo segreto da ricordare su questo PC. Su Windows usa DPAPI (leggibile solo
// dallo stesso utente di Windows); sugli altri sistemi lo restituisce invariato.
QByteArray protectLocal(const QByteArray &secret);
QByteArray unprotectLocal(const QByteArray &blob);

} // namespace Crypto

// Lettura/scrittura dei file nella cartella nascosta .data dell'archivio.
// Con una chiave impostata (utente collegato) i file vengono scritti cifrati;
// un file in chiaro viene rifiutato (Plain): potrebbe essere stato sostituito a mano.
// Gli archivi delle vecchie versioni, in chiaro, si convertono una volta sola con importPlain().
namespace DataStore {

void setKey(const QByteArray &key32);   // vuota = nessuna cifratura
bool hasKey();

bool write(const QString &path, const QByteArray &plain);

enum class ReadStatus { Ok, Missing, Locked, Plain };   // Locked = cifrato con un'altra chiave o danneggiato
QByteArray read(const QString &path, ReadStatus *status = nullptr);
bool importPlain(const QString &path);   // cifra sul posto un vecchio file in chiaro

} // namespace DataStore

#endif // CRYPTO_H
