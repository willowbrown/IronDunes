; Inno Setup script for Iron Dunes. Build with make-installer.ps1 (needs the packaged Windows build in ..\Package\Windows).
#define AppName "Iron Dunes"
#define AppVersion "1.0.0"
#define AppExe "IronDunes.exe"
#ifndef GameDir
  #define GameDir "..\Package\Windows"
#endif

[Setup]
AppId={{6F0C2B8E-3D5A-4C1B-9E47-8A21D4F7B9C3}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=WilBrown Creative
AppPublisherURL=https://wilbrown.net/irondunes/
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
SetupIconFile=..\Build\Windows\Application.ico
UninstallDisplayIcon={app}\IronDunes.ico
ChangesAssociations=yes
UninstallDisplayName={#AppName}
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
OutputDir=..\Package\Installer
OutputBaseFilename=IronDunes-Setup

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#GameDir}\*"; DestDir: "{app}"; Excludes: "*.pdb,Saved\*"; Flags: ignoreversion recursesubdirs createallsubdirs

; A separate icon file: Windows can keep showing an exe's old picture from an earlier install.
Source: "..\Build\Windows\Application.ico"; DestDir: "{app}"; DestName: "IronDunes.ico"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\IronDunes.ico"
Name: "{group}\Start a server (nobody playing)"; Filename: "{app}\Start Server.bat"; WorkingDir: "{app}"; IconFilename: "{app}\IronDunes.ico"
Name: "{group}\How to play"; Filename: "{app}\HOW TO PLAY.txt"
Name: "{group}\Install Tailscale (play over the internet)"; Filename: "{app}\Install Tailscale.bat"; WorkingDir: "{app}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\IronDunes.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "Play {#AppName}"; Flags: nowait postinstall skipifsilent
