; Installer Windows di Sagra Ordini (Inno Setup 6).
; Prima crea dist\SagraOrdini, poi:  ISCC.exe scripts\installer_windows.iss
#define AppName "Sagra Ordini"
#define AppVersion "0.9.2"

[Setup]
AppId={{B7C0B1E4-6C0B-4C55-9D0E-5A3B6E0F8A21}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Sagra Ordini
DefaultDirName={autopf}\SagraOrdini
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename=SagraOrdini-Setup
SetupIconFile=..\resources\icon.ico
UninstallDisplayIcon={app}\SagraOrdini.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
AppMutex=SagraOrdiniInEsecuzione

[Languages]
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "firewall"; Description: "Permetti il collegamento cassa-cucina nel firewall (solo reti private, stessa rete locale)"; GroupDescription: "Rete:"

[Files]
Source: "..\dist\SagraOrdini\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\SagraOrdini.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\SagraOrdini.exe"; Tasks: desktopicon

[Run]
; si tolgono prima le regole di un'installazione precedente, per non duplicarle
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Sagra Ordini"" program=""{app}\SagraOrdini.exe"""; Flags: runhidden; Tasks: firewall
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Sagra Ordini"" dir=in action=allow program=""{app}\SagraOrdini.exe"" protocol=TCP localport=45454 remoteip=localsubnet profile=private"; Flags: runhidden; Tasks: firewall
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Sagra Ordini"" dir=in action=allow program=""{app}\SagraOrdini.exe"" protocol=UDP localport=45455 remoteip=localsubnet profile=private"; Flags: runhidden; Tasks: firewall
Filename: "{app}\SagraOrdini.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Sagra Ordini"" program=""{app}\SagraOrdini.exe"""; Flags: runhidden; RunOnceId: "FirewallSagra"

[Code]
// Alla disinstallazione si può scegliere di cancellare anche profili e dati (mai i PDF).
// In modalità silenziosa i dati restano, a meno di aggiungere /CANCELLADATI=1
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Code: Integer;
  Wipe: Boolean;
begin
  if CurUninstallStep <> usUninstall then exit;
  if ExpandConstant('{param:CANCELLADATI|0}') = '1' then
    Wipe := True
  else
    Wipe := SuppressibleMsgBox(
      'Vuoi cancellare anche tutti i profili e i dati salvati su questo computer?' + #13#10#13#10 +
      'Verranno eliminati per sempre: profili e password, menu, ordini, storico, impostazioni e codice cucina.' + #13#10#13#10 +
      'I PDF (riepiloghi e scontrini) NON verranno toccati.' + #13#10#13#10 +
      'Scegli No se pensi di reinstallare il programma.',
      mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
  if not Wipe then exit;
  if not Exec(ExpandConstant('{app}\SagraOrdini.exe'), '--cancella-dati', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
    SuppressibleMsgBox('Alcuni dati non sono stati cancellati. Controlla la cartella degli archivi ed elimina a mano le cartelle ".data".', mbError, MB_OK, IDOK);
end;
