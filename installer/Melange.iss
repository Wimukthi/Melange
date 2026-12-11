; Inno Setup script of Melange.  Run installer\build.ps1, which passes the version and the folder of the build.
; For one person, without administrator rights: the program's folder stays writable, so Melange.ini lives beside it.
#ifndef AppVersion
#error Run installer\build.ps1
#endif

[Setup]
AppId={{6E0B0A1C-6B52-4E6E-9E6B-5B7C3C0A8D41}
AppName=Melange
AppVersion={#AppVersion}
AppVerName=Melange {#AppVersion}
AppPublisher=Wimukthi Bandara
DefaultDirName={localappdata}\Programs\Melange
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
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

[Files]
Source: "{#BuildDir}\Melange.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\examples\*"; DestDir: "{app}\examples"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\schemes\*"; DestDir: "{app}\schemes"; Flags: ignoreversion
Source: "..\library\*"; DestDir: "{app}\library"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist

[Icons]
Name: "{autoprograms}\Melange"; Filename: "{app}\Melange.exe"
Name: "{autodesktop}\Melange"; Filename: "{app}\Melange.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Classes\.ohm"; ValueType: string; ValueData: "Melange.Circuit"; Flags: uninsdeletevalue; Tasks: ohmfiles
Root: HKCU; Subkey: "Software\Classes\Melange.Circuit"; ValueType: string; ValueData: "Melange circuit"; Flags: uninsdeletekey; Tasks: ohmfiles
Root: HKCU; Subkey: "Software\Classes\Melange.Circuit\DefaultIcon"; ValueType: string; ValueData: "{app}\Melange.exe,0"; Tasks: ohmfiles
Root: HKCU; Subkey: "Software\Classes\Melange.Circuit\shell\open\command"; ValueType: string; ValueData: """{app}\Melange.exe"" ""%1"""; Tasks: ohmfiles

[Run]
Filename: "{app}\Melange.exe"; Description: "Start Melange"; Flags: nowait postinstall skipifsilent
; An update runs silently: the new version starts by itself.
Filename: "{app}\Melange.exe"; Flags: nowait; Check: WizardSilent
