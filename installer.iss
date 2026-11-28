#define PieMenuVersion "0.1.4"

[Setup]
AppId={{4B18303A-E5DE-4FCA-A3BD-150C01072D01}
AppName=lk_PieMenu
AppVersion={#PieMenuVersion}
AppPublisher=lee2key
DefaultDirName={localappdata}\Programs\PieMenu
DefaultGroupName=PieMenu
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=build
OutputBaseFilename=lk_PieMenu-Setup-{#PieMenuVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
UninstallDisplayIcon={app}\PieMenu.exe
UninstallDisplayName=lk_PieMenu
SetupIconFile=app.ico

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "build\PieMenu.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "assets\fonts\OFL.txt"; DestDir: "{app}\licenses\RobotoFlex"; Flags: ignoreversion

[Icons]
Name: "{group}\PieMenu"; Filename: "{app}\PieMenu.exe"
Name: "{autodesktop}\PieMenu"; Filename: "{app}\PieMenu.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "PieMenu"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\PieMenu.exe"; Description: "Launch PieMenu"; Flags: nowait postinstall skipifsilent
