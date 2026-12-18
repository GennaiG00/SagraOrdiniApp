#include "kitchenlink.h"
#include "crypto.h"

#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QtEndian>

namespace KitchenLink {

namespace {
QByteArray derive(const QByteArray &master, const QByteArray &label, const QString &a, const QString &b) {
    return QMessageAuthenticationCode::hash(label + '|' + a.toUtf8() + '|' + b.toUtf8(), master,
                                            QCryptographicHash::Sha256);
}
} // namespace

QString newCode() {
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // niente 0/O e 1/I
    QString code;
    for (const char c : Crypto::randomBytes(CodeLength)) code += QChar(alphabet[uchar(c) % 32]);
    return code;
}

QString normalizeCode(const QString &code) {
    QString c = code.toUpper();
    c.remove(QRegularExpression("[^A-Z0-9]"));
    return c;
}

QString displayCode(const QString &code) { return code.left(CodeLength / 2) + "-" + code.mid(CodeLength / 2); }

QByteArray masterKey(const QString &code, const QByteArray &salt) {
    return Crypto::deriveKey(normalizeCode(code), salt, 200000);
}

QString proof(const QByteArray &master, const char *role, const QString &cashNonce, const QString &kitchenNonce) {
    return QString::fromLatin1(derive(master, QByteArray("prova-") + role, cashNonce, kitchenNonce).toHex());
}

Channel::Channel(const QByteArray &master, const QString &cashNonce, const QString &kitchenNonce, bool isCash) {
    const QByteArray fromCash = derive(master, "cassa>cucina", cashNonce, kitchenNonce);
    const QByteArray fromKitchen = derive(master, "cucina>cassa", cashNonce, kitchenNonce);
    m_sendKey = isCash ? fromCash : fromKitchen;
    m_recvKey = isCash ? fromKitchen : fromCash;
}

QByteArray Channel::wrap(const QByteArray &json) {
    QByteArray plain(8, Qt::Uninitialized);
    qToBigEndian(m_sendSeq++, plain.data());
    return Crypto::seal(m_sendKey, plain + json).toBase64() + '\n';
}

bool Channel::unwrap(const QByteArray &line, QJsonObject *message) {
    QByteArray plain;
    if (!isValid() || !Crypto::open(m_recvKey, QByteArray::fromBase64(line.trimmed()), &plain) || plain.size() < 8)
        return false;
    if (qFromBigEndian<quint64>(plain.constData()) != m_recvSeq) return false;
    ++m_recvSeq;
    const auto doc = QJsonDocument::fromJson(plain.mid(8));
    if (!doc.isObject()) return false;
    *message = doc.object();
    return true;
}

} // namespace KitchenLink
