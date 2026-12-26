[Setup]
AppId=LucasLG92.Emite
AppName=Emite
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
VersionInfoTextVersion={#AppVersion}.0
VersionInfoDescription=Emite {#AppVersion} - Obsidian
VersionInfoProductName=Emite
VersionInfoProductVersion={#AppVersion}.0
AppPublisher=LucasLG92
AppPublisherURL=https://github.com/LucasLG92/Emite
DefaultDirName={localappdata}\Programs\Emite
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern
UninstallDisplayIcon={app}\Emite.exe
OutputDir=build
OutputBaseFilename=Emite-{#AppVersion}-Windows-x64-Setup
Compression=lzma2/fast
SolidCompression=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "build\Emite\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\Emite"; Filename: "{app}\Emite.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\Emite"; Filename: "{app}\Emite.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\Emite.exe"; Description: "{cm:LaunchProgram,Emite}"; Flags: nowait postinstall skipifsilent
