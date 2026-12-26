; Inno Setup script of Melange.  Run installer\build.ps1, which passes the version and the folder of the build.
; Into Program Files, for everyone on the computer, so it asks for administrator rights.  The program keeps each person's
; settings in %LOCALAPPDATA%\Melange then.  Up to 0.9.0 it installed for one person in %LOCALAPPDATA%\Programs\Melange;
; such an installation is removed first, and the program takes over the Melange.ini that stays there.
#ifndef AppVersion
#error Run installer\build.ps1
#endif

[Setup]
AppId={{6E0B0A1C-6B52-4E6E-9E6B-5B7C3C0A8D41}
AppName=Melange
AppVersion={#AppVersion}
AppVerName=Melange {#AppVersion}
AppPublisher=Wimukthi Bandara
DefaultDirName={autopf}\Melange
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=admin
OutputDir={#BuildDir}\installer
OutputBaseFilename=MelangeSetup-{#AppVersion}-x64
SetupIconFile=..\src\app\app.ico
UninstallDisplayIcon={app}\Melange.exe
VersionInfoVersion={#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern dynamic
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked
Name: "ohmfiles"; Description: "Open .ohm circuits with Melange"

; The examples of 0.13.0 and before, now in folders by subject.
[InstallDelete]
Type: files; Name: "{app}\examples\01-Basic\??-*.ohm"
Type: files; Name: "{app}\examples\02-Advanced\??-*.ohm"
; Its number in 0.14.0; it is 15 now.
Type: files; Name: "{app}\examples\13-Microcontroller and control\05-control-loop.ohm"
; In 0.15.0 it had the name of another example, and hid it.
Type: files; Name: "{app}\examples\13-Microcontroller and control\07-night-light.ohm"
Type: dirifempty; Name: "{app}\examples\01-Basic"
Type: dirifempty; Name: "{app}\examples\02-Advanced"

[Files]
Source: "{#BuildDir}\Melange.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\examples\*"; DestDir: "{app}\examples"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\schemes\*"; DestDir: "{app}\schemes"; Flags: ignoreversion
Source: "..\layouts\*"; DestDir: "{app}\layouts"; Flags: ignoreversion
Source: "..\kinds\*"; DestDir: "{app}\kinds"; Flags: ignoreversion
Source: "..\lib\*"; DestDir: "{app}\lib"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Melange"; Filename: "{app}\Melange.exe"
Name: "{autodesktop}\Melange"; Filename: "{app}\Melange.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.ohm"; ValueType: string; ValueData: "Melange.Circuit"; Flags: uninsdeletevalue; Tasks: ohmfiles
Root: HKA; Subkey: "Software\Classes\Melange.Circuit"; ValueType: string; ValueData: "Melange circuit"; Flags: uninsdeletekey; Tasks: ohmfiles
Root: HKA; Subkey: "Software\Classes\Melange.Circuit\DefaultIcon"; ValueType: string; ValueData: "{app}\Melange.exe,0"; Tasks: ohmfiles
Root: HKA; Subkey: "Software\Classes\Melange.Circuit\shell\open\command"; ValueType: string; ValueData: """{app}\Melange.exe"" ""%1"""; Tasks: ohmfiles

[Run]
Filename: "{app}\Melange.exe"; Description: "Start Melange"; Flags: nowait postinstall skipifsilent
; An update runs silently: the new version starts by itself.
Filename: "{app}\Melange.exe"; Flags: nowait runasoriginaluser; Check: WizardSilent

[Code]
{ Its uninstaller lies where any program of the person can write, so it runs with the person's rights, not ours. }
procedure RemoveOnePersonInstallation;
var
  Uninstaller: String;
  Code: Integer;
begin
  if not RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{6E0B0A1C-6B52-4E6E-9E6B-5B7C3C0A8D41}_is1',
                             'UninstallString', Uninstaller) then
    exit;
  Uninstaller := RemoveQuotes(Uninstaller);
  if FileExists(Uninstaller) then
    if not ExecAsOriginalUser(Uninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
      Log('The installation for one person could not be removed: ' + IntToStr(Code));
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
    RemoveOnePersonInstallation;
end;
