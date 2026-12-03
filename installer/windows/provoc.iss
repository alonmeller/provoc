#define AppName "ProVoc"
#define AppVersion "1.0.0"
#define Build "..\..\build\ProVoc_artefacts\Release"

[Setup]
AppId={{7B2E4D61-7C9B-4A55-9C3C-6A1F2D9E1A66}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Alon Meller
DefaultDirName={autopf}\ProVoc
DefaultGroupName=ProVoc
OutputDir=..\..\dist
OutputBaseFilename=ProVoc-Windows-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=provoc.ico
UninstallDisplayIcon={app}\ProVoc.exe
WizardStyle=modern

[Types]
Name: "full"; Description: "Full installation"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in (Ableton Live, Reaper, Cubase, FL Studio ...)"; Types: full custom
Name: "app"; Description: "ProVoc stand-alone application"; Types: full custom

[Files]
Source: "{#Build}\VST3\ProVoc.vst3\*"; DestDir: "{commoncf64}\VST3\ProVoc.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Build}\Standalone\ProVoc.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\ProVoc"; Filename: "{app}\ProVoc.exe"; Components: app
Name: "{autodesktop}\ProVoc"; Filename: "{app}\ProVoc.exe"; Components: app; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Components: app

[Run]
Filename: "{app}\ProVoc.exe"; Description: "Launch ProVoc"; Flags: nowait postinstall skipifsilent; Components: app
