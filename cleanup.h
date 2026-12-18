#ifndef CLEANUP_H
#define CLEANUP_H

// Cancellazione dei dati alla disinstallazione (SagraOrdini.exe --cancella-dati, vedi installer_windows.iss).
namespace Cleanup {

// Elimina profili, codici, impostazioni e i file dati (.data) degli archivi dell'utente di Windows corrente.
// I PDF (Riepiloghi, Scontrini) e qualsiasi altro file non vengono toccati.
// Restituisce false se qualcosa non è stato cancellato.
bool removeUserData();

} // namespace Cleanup

#endif // CLEANUP_H
