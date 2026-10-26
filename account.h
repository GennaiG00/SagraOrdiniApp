#ifndef ACCOUNT_H
#define ACCOUNT_H

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>

// Utente collegato in questa sessione dell'app
struct Session {
    QString uid;
    QString email;
    QString displayName;
    QByteArray dataKey;    // chiave che cifra i dati dei suoi archivi su questo PC
    bool offline = false;  // accesso fatto senza internet

    // Nome della cartella dell'account dentro la cartella archivi (leggibile + parte dell'id)
    QString folderName() const;
};

namespace Account {

// ---------------------------------------------------------------------------
// Servizio online (Firebase Authentication, API REST)
// ---------------------------------------------------------------------------
bool isConfigured();

struct Reply {
    bool ok = false;
    bool network = false;   // nessuna risposta dal server (internet assente)
    QString code;           // codice errore Firebase, es. EMAIL_EXISTS
    QJsonObject body;
    QString message() const;   // spiegazione in italiano
};

Reply signUp(const QString &email, const QString &password);
Reply signIn(const QString &email, const QString &password);
Reply setDisplayName(const QString &idToken, const QString &name);
Reply sendVerifyEmail(const QString &idToken);
Reply sendPasswordReset(const QString &email);

// ---------------------------------------------------------------------------
// Dati dell'account salvati su questo PC (in una cartella nascosta di sistema):
// servono per l'accesso offline e per custodire la chiave dei dati.
// La password non viene mai salvata: la chiave dati è "chiusa" con una chiave
// derivata dalla password e, in copia, con il codice di recupero.
// ---------------------------------------------------------------------------
struct Local {
    bool exists = false;
    QString uid;
    QString email;
    QString displayName;
    QDateTime lastOnline;
    bool blocked = false;
    QJsonObject vault;
};

Local loadByUid(const QString &uid);
Local loadByEmail(const QString &email);
void save(const Local &local);

// Crea una nuova chiave dati; restituisce il codice di recupero da mostrare una sola volta
QString createVault(Local &local, const QString &password, QByteArray *dataKey);
bool unlockWithPassword(const Local &local, const QString &password, QByteArray *dataKey);
bool unlockWithRecoveryCode(const Local &local, const QString &code, QByteArray *dataKey);
void rewrapWithPassword(Local &local, const QString &password, const QByteArray &dataKey);

} // namespace Account

#endif // ACCOUNT_H
