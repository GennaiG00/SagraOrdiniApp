#include "account.h"
#include "appconfig.h"
#include "crypto.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

QString Session::folderName() const {
    QString name = displayName;
    name.replace(QRegularExpression("[^A-Za-z0-9 _\\-àèéìòùÀÈÉÌÒÙ]"), "");
    name = name.simplified();
    if (name.isEmpty()) name = "account";
    return QString("%1_%2").arg(name, uid.left(6));
}

namespace Account {

namespace {

const char *IdentityBase = "https://identitytoolkit.googleapis.com/v1/accounts:";

Reply post(const QString &method, const QJsonObject &payload) {
    QNetworkAccessManager nam;
    QNetworkRequest request(QUrl(QString("%1%2?key=%3").arg(IdentityBase, method, AppConfig::FirebaseApiKey)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("X-Firebase-Locale", "it");   // email di Firebase in italiano
    request.setTransferTimeout(15000);

    QNetworkReply *reply = nam.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    Reply out;
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const QByteArray data = reply->readAll();
    reply->deleteLater();

    if (!status.isValid()) {   // nessuna risposta HTTP: rete assente o server irraggiungibile
        out.network = true;
        out.code = "NETWORK";
        return out;
    }
    out.body = QJsonDocument::fromJson(data).object();
    if (status.toInt() == 200) {
        out.ok = true;
        return out;
    }
    const QString msg = out.body["error"].toObject()["message"].toString();
    out.code = msg.section(" : ", 0, 0).trimmed();
    if (msg.startsWith("API key not valid")) out.code = "API_KEY_INVALID";
    if (out.code.isEmpty()) out.code = QString("HTTP_%1").arg(status.toInt());
    return out;
}

QString accountsDir() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/accounts";
    QDir().mkpath(dir);
    return dir;
}

Local fromJson(const QJsonObject &o) {
    Local l;
    l.exists = true;
    l.uid = o["uid"].toString();
    l.email = o["email"].toString();
    l.displayName = o["displayName"].toString();
    l.lastOnline = QDateTime::fromString(o["lastOnline"].toString(), Qt::ISODate);
    l.blocked = o["blocked"].toBool();
    l.vault = o["vault"].toObject();
    return l;
}

QString normalizeCode(const QString &code) {
    QString c = code.toUpper();
    c.remove(QRegularExpression("[^A-Z0-9]"));
    return c;
}

QByteArray b64(const QString &s) { return QByteArray::fromBase64(s.toLatin1()); }
QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }

} // namespace

bool isConfigured() { return QString(AppConfig::FirebaseApiKey).trimmed().size() > 10; }

QString Reply::message() const {
    if (ok) return QString();
    if (network) return "Nessuna connessione a internet (o server non raggiungibile).";
    if (code == "EMAIL_EXISTS") return "Esiste già un account con questa email.";
    if (code == "INVALID_EMAIL" || code == "MISSING_EMAIL") return "L'indirizzo email non è valido.";
    if (code == "WEAK_PASSWORD") return "Password troppo debole: usa almeno 6 caratteri (meglio 8 o più).";
    if (code == "MISSING_PASSWORD") return "Scrivi la password.";
    if (code == "INVALID_LOGIN_CREDENTIALS" || code == "EMAIL_NOT_FOUND" || code == "INVALID_PASSWORD")
        return "Email o password non corretti.";
    if (code == "USER_DISABLED") return "Questo account è stato bloccato. Contatta l'assistenza.";
    if (code == "TOO_MANY_ATTEMPTS_TRY_LATER") return "Troppi tentativi: riprova tra qualche minuto.";
    if (code == "OPERATION_NOT_ALLOWED")
        return "L'accesso con email e password non è attivo nel progetto Firebase (vedi ACCOUNT_SETUP.md).";
    if (code == "API_KEY_INVALID") return "Chiave Firebase non valida: controlla appconfig.h.";
    return QString("Il server ha risposto con un errore (%1). Riprova.").arg(code);
}

Reply signUp(const QString &email, const QString &password) {
    return post("signUp", {{"email", email}, {"password", password}, {"returnSecureToken", true}});
}

Reply signIn(const QString &email, const QString &password) {
    return post("signInWithPassword", {{"email", email}, {"password", password}, {"returnSecureToken", true}});
}

Reply setDisplayName(const QString &idToken, const QString &name) {
    return post("update", {{"idToken", idToken}, {"displayName", name}, {"returnSecureToken", false}});
}

Reply sendVerifyEmail(const QString &idToken) {
    return post("sendOobCode", {{"requestType", "VERIFY_EMAIL"}, {"idToken", idToken}});
}

Reply sendPasswordReset(const QString &email) {
    return post("sendOobCode", {{"requestType", "PASSWORD_RESET"}, {"email", email}});
}

// ---------------------------------------------------------------------------
Local loadByUid(const QString &uid) {
    QFile f(accountsDir() + "/" + uid + ".json");
    if (uid.isEmpty() || !f.open(QIODevice::ReadOnly)) return {};
    return fromJson(QJsonDocument::fromJson(f.readAll()).object());
}

Local loadByEmail(const QString &email) {
    QDir dir(accountsDir());
    for (const QString &name : dir.entryList({"*.json"}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const Local l = fromJson(QJsonDocument::fromJson(f.readAll()).object());
        if (l.email.compare(email, Qt::CaseInsensitive) == 0) return l;
    }
    return {};
}

void save(const Local &l) {
    const QJsonObject o{{"uid", l.uid},
                        {"email", l.email},
                        {"displayName", l.displayName},
                        {"lastOnline", l.lastOnline.toString(Qt::ISODate)},
                        {"blocked", l.blocked},
                        {"vault", l.vault}};
    QSaveFile f(accountsDir() + "/" + l.uid + ".json");
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
}

QString createVault(Local &l, const QString &password, QByteArray *dataKey) {
    const QByteArray key = Crypto::randomBytes(32);

    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // niente 0/O e 1/I
    const QByteArray rnd = Crypto::randomBytes(20);
    QString code;
    for (int i = 0; i < 20; ++i) {
        if (i && i % 4 == 0) code += '-';
        code += QChar(alphabet[uchar(rnd[i]) % 32]);
    }

    const QByteArray saltPw = Crypto::randomBytes(16);
    const QByteArray saltRc = Crypto::randomBytes(16);
    l.vault = QJsonObject{
        {"v", 1},
        {"saltPw", b64(saltPw)},
        {"keyPw", b64(Crypto::seal(Crypto::deriveKey(password, saltPw), key))},
        {"saltRc", b64(saltRc)},
        {"keyRc", b64(Crypto::seal(Crypto::deriveKey(normalizeCode(code), saltRc), key))},
    };
    if (dataKey) *dataKey = key;
    return code;
}

bool unlockWithPassword(const Local &l, const QString &password, QByteArray *dataKey) {
    const QByteArray kek = Crypto::deriveKey(password, b64(l.vault["saltPw"].toString()));
    return Crypto::open(kek, b64(l.vault["keyPw"].toString()), dataKey);
}

bool unlockWithRecoveryCode(const Local &l, const QString &code, QByteArray *dataKey) {
    const QByteArray kek = Crypto::deriveKey(normalizeCode(code), b64(l.vault["saltRc"].toString()));
    return Crypto::open(kek, b64(l.vault["keyRc"].toString()), dataKey);
}

void rewrapWithPassword(Local &l, const QString &password, const QByteArray &dataKey) {
    const QByteArray saltPw = Crypto::randomBytes(16);
    l.vault["saltPw"] = b64(saltPw);
    l.vault["keyPw"] = b64(Crypto::seal(Crypto::deriveKey(password, saltPw), dataKey));
}

} // namespace Account
