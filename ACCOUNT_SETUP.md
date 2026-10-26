# Account: configurazione e assistenza (super user)

Gli account usano **Firebase Authentication** (Google), piano gratuito "Spark":
nessuna carta di credito, account email/password illimitati, fino a 150 email di
reset password al giorno. I dati delle sagre **non** vanno su Firebase.

## 1. Creare il progetto (una volta sola, 5 minuti)

1. Vai su https://console.firebase.google.com e accedi con il tuo account Google.
2. **Crea un progetto** (es. `sagra-ordini`). Google Analytics non serve: puoi disattivarlo.
3. Nel menu a sinistra: **Authentication → Inizia → Metodo di accesso → Email/password → Attiva → Salva**.
4. **⚙ Impostazioni progetto → Generali**: copia la **Chiave API web**
   (compare dopo aver attivato Authentication).
5. Incollala in `appconfig.h`:
   ```cpp
   inline const char *FirebaseApiKey = "AIza....";
   ```
   e ricompila. La chiave non è segreta: identifica solo il progetto.
6. (Consigliato) **Authentication → Modelli**: imposta la lingua **Italiano** e il nome
   del mittente (es. "Sagra Ordini") per le email di conferma e di reset password.

## 2. Come funziona per il cliente

- **Crea account**: nome utente, email, password (min. 8 caratteri). Riceve un'email di conferma.
- **Accedi** con email e password → si apre la cassa. Lo **schermo cucina non richiede account**:
  si collega alla cassa sulla rete locale.
- **Password dimenticata?** → riceve un link via email, sceglie la nuova password su una pagina
  di Google e poi accede nell'app.
- **Senza internet**: dopo un accesso online, sullo stesso PC può entrare offline per
  14 giorni (`OfflineGraceDays` in `appconfig.h`).
- Al primo accesso su un PC compare un **codice di recupero** da conservare.

## 3. Pannello super user (tu)

Firebase console → **Authentication → Utenti**. Cerca per email; dal menu ⋮ della riga:

| Operazione | Effetto nell'app |
|---|---|
| **Reimposta password** | Al cliente arriva l'email con il link per sceglierne una nuova |
| **Disattiva account** | Non può più accedere; il PC viene bloccato anche offline al primo tentativo online |
| **Attiva account** | Sblocca |
| **Elimina account** | Account cancellato; l'email può essere registrata di nuovo |

Vedi solo: email, nome utente, data di creazione e ultimo accesso. **Non vedi** password
(Firebase salva solo un'impronta) né menu, ordini o incassi, che restano sul PC del cliente.

Nota: un PC rimasto sempre offline può continuare ad aprire la cassa fino alla scadenza
dei 14 giorni anche se l'account è stato disattivato nel frattempo.

## 4. Dove sono i dati e chi li può leggere

```
<cartella archivi>/
  <NomeUtente>_<id>/            ← una cartella per account
    <Archivio>/
      Riepiloghi/               ← PDF delle chiusure: in chiaro, visibili
      .data/                    ← nascosta, file CIFRATI (AES-256 + HMAC)
        owner                   ← id dell'account proprietario
        menu.json, orders.json, impostazioni.json, session.txt
        storico/                ← chiusure e ordini delle giornate chiuse
```

- La chiave che cifra `.data` è diversa per ogni account e per ogni PC. È custodita nella cartella
  dati di sistema dell'app (su Mac: `~/Library/Application Support/SagraOrdini/accounts/`),
  a sua volta chiusa con la password dell'utente e, in copia, con il codice di recupero.
  La password non viene mai salvata.
- Un altro account sullo stesso PC non vede gli archivi altrui e, anche aprendo i file a mano,
  trova solo dati illeggibili.
- **Cambio password via email**: al primo accesso con la nuova password l'app chiede una volta
  la password vecchia **o** il codice di recupero per riaprire gli archivi di quel PC. Senza
  nessuno dei due si può ricominciare da zero: i vecchi archivi restano chiusi (i PDF restano leggibili).
- Gli archivi creati prima degli account vengono proposti per lo spostamento nell'account al primo accesso.

## 5. Limiti attuali (da valutare più avanti)

- Il collegamento cassa ↔ cucina sulla rete locale non è cifrato né protetto da password.
- Il pannello super user è la console Firebase. Un pannello dentro l'app richiederebbe le
  Cloud Functions, che non rientrano nel piano completamente gratuito.
