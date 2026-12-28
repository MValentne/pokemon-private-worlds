; Instalador de Windows. Se compila en .github/workflows/windows.yml con:
;   iscc /DAppVersion=x.y.z infrastructure\windows\installer.iss
; Espera la aplicación ya desplegada en ..\..\dist
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#define AppName "Pokemon Private Worlds"

[Setup]
AppId={{8F3B6C52-1D9A-4E7B-9C2F-5A41D0E7B613}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Proyecto Pokemon Private Worlds
DefaultDirName={autopf}\{#AppName}
DisableProgramGroupPage=yes
DisableDirPage=yes
; Sin permisos de administrador: se instala solo para el usuario.
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.18362
OutputDir=..\..\installer-output
OutputBaseFilename=PokemonPrivateWorlds-Setup
SetupIconFile=..\..\client\windows\emblem.ico
UninstallDisplayIcon={app}\ppw_client.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"

[Files]
Source: "..\..\dist\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\ppw_client.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\ppw_client.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\ppw_client.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
; Actualización desde la aplicación: se vuelve a abrir sola.
Filename: "{app}\ppw_client.exe"; Flags: nowait; Check: Relaunch

[Code]
// Solo la actualización desde la aplicación pide reabrirla; una instalación
// silenciosa corriente (como la prueba del instalador) no abre nada.
function Relaunch: Boolean;
begin
  Result := WizardSilent and (Pos('/RELAUNCH', Uppercase(GetCmdTail)) > 0);
end;
