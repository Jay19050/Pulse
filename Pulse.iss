#define MyAppName "Pulse"
#define MyAppVersion "0.1.2"
#define MyAppPublisher "Pulse"
#define MyAppExeName "Pulse.exe"

[Setup]
SetupIconFile=D:\Pulse\Source\Pulse.ico
AppId={{8F6A7D21-7C8B-4E0A-9B43-PULSE00000001}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\Pulse
DefaultGroupName=Pulse
DisableProgramGroupPage=yes
OutputDir=installer
OutputBaseFilename=PulseSetup
UninstallDisplayIcon={app}\Pulse.ico
Compression=lzma
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "build\Pulse_artefacts\Release\Pulse.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "Source\Pulse.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Pulse"; Filename: "{app}\Pulse.exe"; IconFilename: "{app}\Pulse.ico"
Name: "{autodesktop}\Pulse"; Filename: "{app}\Pulse.exe"; IconFilename: "{app}\Pulse.ico"

[Run]
Filename: "{app}\Pulse.exe"; Description: "Launch Pulse"; Flags: nowait postinstall skipifsilent
