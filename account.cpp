#include "account.h"
#include "crypto.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

QString Session::folderName() const {
    QString name = displayName;
    name.replace(QRegularExpression("[^A-Za-z0-9 _\\-àèéìòùÀÈÉÌÒÙ]"), "");
    name = name.simplified();
    if (name.isEmpty()) name = "account";
    return QString("%1_%2").arg(name, uid.left(6));
}

namespace Account {

namespace {

constexpr int Iterations = 600000;         // PBKDF2 per password e codice di recupero
constexpr int LegacyIterations = 120000;   // profili creati prima della versione 0.9

QString accountsDir() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/accounts";
    QDir().mkpath(dir);
    return dir;
}

QString normalizeCode(const QString &code) {
    QString c = code.toUpper();
    c.remove(QRegularExpression("[^A-Z0-9]"));
    return c;
}

QByteArray b64(const QString &s) { return QByteArray::fromBase64(s.toLatin1()); }
QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }

int iterations(const QJsonObject &vault, const char *key) {
    return qBound(LegacyIterations, vault[QLatin1String(key)].toInt(LegacyIterations), 5000000);
}

} // namespace

QList<Local> all() {
    static const QRegularExpression validId("^[A-Za-z0-9_-]{6,128}$");
    QList<Local> list;
    QDir dir(accountsDir());
    for (const QString &name : dir.entryList({"*.json"}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        Local l;
        l.uid = o["uid"].toString();
        l.displayName = o["displayName"].toString();
        l.vault = o["vault"].toObject();
        if (l.displayName.isEmpty()) l.displayName = "Profilo " + l.uid.left(6);
        // L'id finisce nei percorsi dei file: si accetta solo se corrisponde al nome del file
        if (l.vault.isEmpty() || name != l.uid + ".json" || !validId.match(l.uid).hasMatch()) continue;
        list << l;
    }
    std::sort(list.begin(), list.end(), [](const Local &a, const Local &b) {
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });
    return list;
}

bool save(const Local &l) {
    const QJsonObject o{{"uid", l.uid}, {"displayName", l.displayName}, {"vault", l.vault}};
    const QByteArray data = QJsonDocument(o).toJson();
    QSaveFile f(accountsDir() + "/" + l.uid + ".json");
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

Local create(const QString &displayName, const QString &password, QByteArray *dataKey, QString *recoveryCode) {
    const QByteArray key = Crypto::randomBytes(32);

    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // niente 0/O e 1/I
    const QByteArray rnd = Crypto::randomBytes(20);
    QString code;
    for (int i = 0; i < 20; ++i) {
        if (i && i % 4 == 0) code += '-';
        code += QChar(alphabet[uchar(rnd[i]) % 32]);
    }

    Local l;
    l.uid = QString::fromLatin1(Crypto::randomBytes(16).toHex());
    l.displayName = displayName;
    const QByteArray saltRc = Crypto::randomBytes(16);
    l.vault = QJsonObject{
        {"v", 2},
        {"saltRc", b64(saltRc)},
        {"iterRc", Iterations},
        {"keyRc", b64(Crypto::seal(Crypto::deriveKey(normalizeCode(code), saltRc, Iterations), key))},
    };
    rewrapWithPassword(l, password, key);
    *dataKey = key;
    *recoveryCode = code;
    return l;
}

bool unlockWithPassword(const Local &l, const QString &password, QByteArray *dataKey) {
    const QByteArray kek = Crypto::deriveKey(password, b64(l.vault["saltPw"].toString()), iterations(l.vault, "iterPw"));
    return Crypto::open(kek, b64(l.vault["keyPw"].toString()), dataKey);
}

bool unlockWithRecoveryCode(const Local &l, const QString &code, QByteArray *dataKey) {
    const QByteArray kek =
        Crypto::deriveKey(normalizeCode(code), b64(l.vault["saltRc"].toString()), iterations(l.vault, "iterRc"));
    return Crypto::open(kek, b64(l.vault["keyRc"].toString()), dataKey);
}

void rewrapWithPassword(Local &l, const QString &password, const QByteArray &dataKey) {
    const QByteArray saltPw = Crypto::randomBytes(16);
    l.vault["saltPw"] = b64(saltPw);
    l.vault["iterPw"] = Iterations;
    l.vault["keyPw"] = b64(Crypto::seal(Crypto::deriveKey(password, saltPw, Iterations), dataKey));
}

bool needsRewrap(const Local &l) { return iterations(l.vault, "iterPw") < Iterations; }

} // namespace Account
