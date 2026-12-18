#ifndef ACCOUNT_H
#define ACCOUNT_H

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>

// Profilo aperto in questa sessione dell'app
struct Session {
    QString uid;
    QString displayName;
    QByteArray dataKey;    // chiave che cifra i dati dei suoi archivi su questo PC

    // Nome della cartella del profilo dentro la cartella archivi (leggibile + parte dell'id)
    QString folderName() const;
};

// ---------------------------------------------------------------------------
// Profili locali: esistono solo su questo PC, senza internet e senza email.
// La password non viene mai salvata: la chiave dati è "chiusa" con una chiave
// derivata dalla password e, in copia, con il codice di recupero.
// ---------------------------------------------------------------------------
namespace Account {

struct Local {
    QString uid;
    QString displayName;
    QJsonObject vault;
};

QList<Local> all();             // profili presenti su questo PC, in ordine alfabetico
bool save(const Local &local);  // false = impossibile scrivere su disco

// Nuovo profilo, non ancora salvato. recoveryCode va mostrato una sola volta.
Local create(const QString &displayName, const QString &password, QByteArray *dataKey, QString *recoveryCode);

bool unlockWithPassword(const Local &local, const QString &password, QByteArray *dataKey);
bool unlockWithRecoveryCode(const Local &local, const QString &code, QByteArray *dataKey);
void rewrapWithPassword(Local &local, const QString &password, const QByteArray &dataKey);
bool needsRewrap(const Local &local);   // password protetta con i parametri (più deboli) di una versione precedente

} // namespace Account

#endif // ACCOUNT_H
