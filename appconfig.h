#ifndef APPCONFIG_H
#define APPCONFIG_H

// Configurazione degli account (vedi ACCOUNT_SETUP.md).
namespace AppConfig {

// "Chiave API web" del progetto Firebase:
// console.firebase.google.com → ⚙ Impostazioni progetto → Generali → Chiave API web.
// Non è un segreto (identifica solo il progetto), può stare nel programma.
inline const char *FirebaseApiKey = "AIzaSyCYAOii89zcIvGIXNOoZAJa1iN47gY9gjI";

// Dopo quanti giorni senza internet l'app chiede di nuovo la verifica online dell'account
inline constexpr int OfflineGraceDays = 14;

} // namespace AppConfig

#endif // APPCONFIG_H
