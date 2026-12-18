#include "crypto.h"
#include "aes256.h"

#include <QCryptographicHash>
#include <QFile>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QSaveFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace {
const QByteArray Magic("SGR1");
constexpr int NonceSize = 16;
constexpr int MacSize = 32;

QByteArray hmac(const QByteArray &key, const QByteArray &data) {
    return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
}

QByteArray ctr(const QByteArray &key32, const QByteArray &nonce, const QByteArray &in) {
    aes256::Cipher cipher(reinterpret_cast<const uint8_t *>(key32.constData()));
    QByteArray out(in.size(), Qt::Uninitialized);
    cipher.ctr(reinterpret_cast<const uint8_t *>(nonce.constData()),
               reinterpret_cast<const uint8_t *>(in.constData()),
               reinterpret_cast<uint8_t *>(out.data()), size_t(in.size()));
    return out;
}

QByteArray g_key;
} // namespace

namespace Crypto {

QByteArray randomBytes(int count) {
    QByteArray out(count, Qt::Uninitialized);
    auto *gen = QRandomGenerator::system();   // generatore crittografico del sistema
    for (int i = 0; i < count; ++i) out[i] = char(gen->generate() & 0xFF);
    return out;
}

QByteArray deriveKey(const QString &password, const QByteArray &salt, int iterations) {
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(), salt, iterations, 32);
}

bool isSealed(const QByteArray &data) {
    return data.size() >= Magic.size() + NonceSize + MacSize && data.startsWith(Magic);
}

QByteArray seal(const QByteArray &key32, const QByteArray &plain) {
    const QByteArray encKey = hmac(key32, "sagra-enc");
    const QByteArray macKey = hmac(key32, "sagra-mac");
    const QByteArray nonce = randomBytes(NonceSize);
    QByteArray out = Magic + nonce + ctr(encKey, nonce, plain);
    out += hmac(macKey, out);
    return out;
}

bool open(const QByteArray &key32, const QByteArray &sealed, QByteArray *plain) {
    if (!isSealed(sealed) || key32.size() != 32) return false;
    const QByteArray encKey = hmac(key32, "sagra-enc");
    const QByteArray macKey = hmac(key32, "sagra-mac");
    const QByteArray body = sealed.left(sealed.size() - MacSize);
    if (!equal(hmac(macKey, body), sealed.right(MacSize))) return false;
    const QByteArray nonce = body.mid(Magic.size(), NonceSize);
    if (plain) *plain = ctr(encKey, nonce, body.mid(Magic.size() + NonceSize));
    return true;
}

bool equal(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) diff |= uchar(a[i]) ^ uchar(b[i]);
    return diff == 0;
}

#ifdef Q_OS_WIN
static QByteArray dpapi(const QByteArray &data, bool protect) {
    DATA_BLOB in{DWORD(data.size()), reinterpret_cast<BYTE *>(const_cast<char *>(data.constData()))};
    DATA_BLOB out{0, nullptr};
    const BOOL ok = protect ? CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                            : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok) return {};
    const QByteArray result(reinterpret_cast<const char *>(out.pbData), int(out.cbData));
    LocalFree(out.pbData);
    return result;
}
QByteArray protectLocal(const QByteArray &secret) { return dpapi(secret, true); }
QByteArray unprotectLocal(const QByteArray &blob) { return blob.isEmpty() ? QByteArray() : dpapi(blob, false); }
#else
QByteArray protectLocal(const QByteArray &secret) { return secret; }
QByteArray unprotectLocal(const QByteArray &blob) { return blob; }
#endif

} // namespace Crypto

namespace DataStore {

void setKey(const QByteArray &key32) { g_key = key32; }
bool hasKey() { return g_key.size() == 32; }

bool write(const QString &path, const QByteArray &plain) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(hasKey() ? Crypto::seal(g_key, plain) : plain);
    return file.commit();
}

QByteArray read(const QString &path, ReadStatus *status) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (status) *status = ReadStatus::Missing;
        return {};
    }
    const QByteArray raw = file.readAll();
    if (!Crypto::isSealed(raw)) {
        const bool accepted = raw.isEmpty() || !hasKey();   // con una chiave attiva, niente file in chiaro
        if (status) *status = accepted ? ReadStatus::Ok : ReadStatus::Plain;
        return accepted ? raw : QByteArray();
    }
    QByteArray plain;
    if (hasKey() && Crypto::open(g_key, raw, &plain)) {
        if (status) *status = ReadStatus::Ok;
        return plain;
    }
    if (status) *status = ReadStatus::Locked;
    return {};
}

bool importPlain(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QByteArray raw = file.readAll();
    file.close();
    return raw.isEmpty() || Crypto::isSealed(raw) || write(path, raw);
}

} // namespace DataStore
