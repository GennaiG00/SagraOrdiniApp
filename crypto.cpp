#include "crypto.h"
#include "aes256.h"

#include <QCryptographicHash>
#include <QFile>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QSaveFile>

namespace {
const QByteArray Magic("SGR1");
constexpr int NonceSize = 16;
constexpr int MacSize = 32;

QByteArray hmac(const QByteArray &key, const QByteArray &data) {
    return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
}

bool equalConstantTime(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) diff |= uchar(a[i]) ^ uchar(b[i]);
    return diff == 0;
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
    if (!equalConstantTime(hmac(macKey, body), sealed.right(MacSize))) return false;
    const QByteArray nonce = body.mid(Magic.size(), NonceSize);
    if (plain) *plain = ctr(encKey, nonce, body.mid(Magic.size() + NonceSize));
    return true;
}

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
    if (!Crypto::isSealed(raw)) {   // vecchio file in chiaro
        if (status) *status = ReadStatus::Ok;
        return raw;
    }
    QByteArray plain;
    if (hasKey() && Crypto::open(g_key, raw, &plain)) {
        if (status) *status = ReadStatus::Ok;
        return plain;
    }
    if (status) *status = ReadStatus::Locked;
    return {};
}

} // namespace DataStore
