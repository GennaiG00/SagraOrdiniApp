# Profili, password e sicurezza

Dalla versione 0.9 non servono più account online, email o internet: ogni computer ha i suoi
**profili locali**, protetti da una password.

## 1. Come funziona

- **Primo avvio**: si sceglie il nome del profilo e una password (min. 8 caratteri). Compare una sola
  volta un **codice di recupero**: va scritto e conservato.
- **Avvii successivi**: si sceglie il profilo e si scrive la password.
- **Cambia o recupera la password**: serve la password attuale oppure il codice di recupero.
  Senza nessuno dei due i dati **non si possono recuperare**, nemmeno dall'assistenza.
- **Schermo cucina**: non richiede un profilo, ma il codice cucina mostrato dalla cassa.
- I profili creati con la versione precedente (account online) restano nell'elenco e si aprono con
  l'ultima password usata su quel computer.

## 2. Collegamento cassa ↔ cucina

- Il codice cucina è generato dalla cassa (10 caratteri, es. `ABCDE-FGHJK`): Menu ☰ → Codice cucina.
- Il codice non viaggia mai sulla rete. Cassa e cucina dimostrano entrambe di conoscerlo, poi ogni
  messaggio è cifrato e autenticato (AES-256 + HMAC-SHA256, chiavi nuove a ogni collegamento).
- Cassa e cucina devono avere la **stessa versione** del programma (dalla 0.9 in poi).
- La cucina può spuntare i piatti e segnare gli esauriti; non può annullare ordini né cambiare il menu.

## 3. Dove sono i dati

```
<cartella archivi>/
  <NomeProfilo>_<id>/
    <Archivio>/
      Riepiloghi/     ← PDF delle chiusure: in chiaro
      Scontrini/      ← PDF degli ordini: in chiaro (possono contenere i nomi dei clienti)
      .data/          ← file CIFRATI: menu, ordini, impostazioni, storico
```

- La chiave che cifra `.data` è custodita nella cartella dati dell'app (`accounts/`), chiusa con la
  password e, in copia, con il codice di recupero. **Per una copia di riserva completa servono sia la
  cartella archivi sia la cartella `accounts/`.**
  - Windows: `%APPDATA%\SagraOrdini\SagraOrdini\accounts`
  - Mac: `~/Library/Application Support/SagraOrdini/SagraOrdini/accounts`
- Se un file di `.data` viene sostituito con uno non cifrato, l'archivio non si apre.
- Gli archivi in chiaro delle vecchie versioni si importano una volta sola, dopo conferma.

## 4. Disinstallazione

Disinstallando il programma da Windows viene chiesto se cancellare anche **profili e dati**:

- **Sì**: si eliminano per sempre profili, menu, ordini, storico, impostazioni e codice cucina.
  I PDF in `Riepiloghi` e `Scontrini` restano dove sono.
- **No** (predefinito): resta tutto, e reinstallando il programma si ritrovano profili e archivi.

Vale per l'utente di Windows che disinstalla. I dati copiati altrove (chiavette, copie di riserva) non vengono toccati.

## 5. Limiti

- I PDF sono leggibili da chiunque usi il computer: a fine sagra conviene cancellare gli scontrini.
- Chi può usare il computer può comunque cancellare i file: fare copie di riserva.
- Su Windows il codice cucina "ricordato" è protetto con l'utente di Windows; su Mac è salvato in chiaro.
