; Windows installer (Inno Setup 6), compiled by package-installer.ps1
; Needs AppVersion and SourceFolder (the content of the zip)

[Setup]
; Never change it : a new version replaces the installed one thanks to it
AppId={{6B1E0A52-3C0F-4B0E-9D53-7A1C55E0A500}
AppName=AmigaEmu
AppVersion={#AppVersion}
AppVerName=AmigaEmu {#AppVersion}
AppPublisher=Tom1975
AppPublisherURL=https://github.com/Tom1975/AmigaEmu
AppSupportURL=https://github.com/Tom1975/AmigaEmu/issues
AppUpdatesURL=https://github.com/Tom1975/AmigaEmu/releases
LicenseFile={#SourceFolder}\LICENSE
SetupIconFile=..\resource\AmigaEmu.ico
UninstallDisplayIcon={app}\AmigaEmu.exe
DefaultDirName={autopf}\AmigaEmu
DisableProgramGroupPage=yes
; For the current user, without administrator rights, or for everybody : asked at start
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceFolder}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
; The configuration goes to the folder of the user (Application.cpp)
Source: "installed.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\AmigaEmu"; Filename: "{app}\AmigaEmu.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\AmigaEmu"; Filename: "{app}\AmigaEmu.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\AmigaEmu.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,AmigaEmu}"; Flags: nowait postinstall skipifsilent
