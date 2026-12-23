; OpenPickup Windows x64 1-Click Installer (Inno Setup 6)
; Automatically installs VST3, CLAP, and Standalone (ASIO/WASAPI)

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif

#ifndef ArtifactsDir
  #define ArtifactsDir "..\build\plugin\OpenPickup_artefacts\Release"
#endif

#ifndef OutputDir
  #define OutputDir "..\dist\installer"
#endif

[Setup]
AppId={{8D6B2A14-9C4F-4E81-A67C-2F3C4E8A5B19}
AppName=OpenPickup
AppVersion={#AppVersion}
AppVerName=OpenPickup {#AppVersion}
AppPublisher=OpenPickup (Open Source — GNU GPLv3)
AppPublisherURL=https://github.com/Yasin451/OpenPickup
AppSupportURL=https://github.com/Yasin451/OpenPickup/issues
DefaultDirName={autopf}\OpenPickup
DefaultGroupName=OpenPickup
AllowNoIcons=yes
LicenseFile=..\LICENSE
SetupIconFile=..\assets\openpickup_app_icon.ico
UninstallDisplayIcon={app}\OpenPickup.exe
OutputDir={#OutputDir}
OutputBaseFilename=OpenPickup-Setup-Windows-x64
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
DisableProgramGroupPage=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full installation (VST3 + CLAP + Standalone ASIO App)"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 Plugin (REAPER, Cubase, Ableton, FL Studio, Studio One)"; Types: full custom
Name: "clap"; Description: "CLAP Plugin (REAPER, Bitwig, Studio One)"; Types: full custom
Name: "standalone"; Description: "Standalone App with native ASIO & WASAPI support"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut for OpenPickup Standalone"; GroupDescription: "Additional shortcuts:"; Components: standalone

[Files]
; VST3 Bundle -> C:\Program Files\Common Files\VST3\OpenPickup.vst3\
Source: "{#ArtifactsDir}\VST3\OpenPickup.vst3\*"; DestDir: "{commoncf}\VST3\OpenPickup.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3

; CLAP Plugin -> C:\Program Files\Common Files\CLAP\OpenPickup.clap
Source: "{#ArtifactsDir}\CLAP\OpenPickup.clap"; DestDir: "{commoncf}\CLAP"; Flags: ignoreversion; Components: clap

; Standalone Application -> C:\Program Files\OpenPickup\OpenPickup.exe
Source: "{#ArtifactsDir}\Standalone\OpenPickup.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone

[Icons]
Name: "{group}\OpenPickup"; Filename: "{app}\OpenPickup.exe"; Components: standalone
Name: "{group}\Uninstall OpenPickup"; Filename: "{uninstallexe}"
Name: "{autodesktop}\OpenPickup"; Filename: "{app}\OpenPickup.exe"; Tasks: desktopicon; Components: standalone

[Run]
Filename: "{app}\OpenPickup.exe"; Description: "Launch OpenPickup Standalone"; Flags: nowait postinstall skipifsilent unchecked; Components: standalone
