# Pagina per gli ordini dal telefono

Il QR per i clienti apre questa pagina (`index.html`). Finché non è pubblicata su internet, il QR
porta a un errore 404. Si pubblica **una volta sola**: menu e prezzi sono dentro il QR, quindi quando
cambi il menu basta rigenerare il QR, non la pagina.

## Pubblicarla gratis con GitHub Pages

1. Entra su https://github.com e apri https://github.com/new
2. Nome del repository: `sagra-ordina`. Scegli **Public**, poi **Create repository**.
3. Clicca **uploading an existing file**, trascina il file `index.html` di questa cartella e premi **Commit changes**.
   Carica solo questo file, non il resto del progetto.
4. Vai in **Settings → Pages**. In *Branch* scegli `main` e `/ (root)`, poi **Save**.
5. Dopo 1-2 minuti la pagina è su `https://TUOUTENTE.github.io/sagra-ordina/`
   (con il tuo nome utente GitHub al posto di TUOUTENTE).

Aprendo l'indirizzo a mano deve comparire "Apri questa pagina scansionando il QR che trovi in cassa":
vuol dire che funziona.

## Nell'app

Menu ☰ → QR per i clienti: scrivi l'indirizzo e aspetta la scritta verde
**"La pagina risponde: il QR è pronto"**. Poi provalo con il tuo telefono prima di stamparlo.

La pagina non invia dati a nessuno: nome, numero e piatti restano nel telefono del cliente e nel QR
che mostra in cassa. Serve un browser aggiornato (Chrome 80+, Safari 16.4+).
