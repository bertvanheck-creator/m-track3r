; M-Track3r installer (Inno Setup 6), 0.3.134. Built by installer\build_installer.ps1, which passes /DAppVer= /DStageDir= /DOutDir= (and /DSign=1 /S... to sign).
; It replaced the IExpress + PowerShell installer: that one ran a hidden PowerShell with -ExecutionPolicy Bypass, which antivirus programs and SmartScreen treat as suspicious.
; This one is a normal setup program: a per-user install (no administrator rights), a folder page, shortcuts, the .tkr file association, a real uninstaller
; (Settings > Apps) and an upgrade that keeps the folder of the earlier install. The old PowerShell installs (versions up to 0.3.133) are taken over: their folder is
; the default, and their shortcuts and Uninstall entry are replaced.

#ifndef AppVer
  #define AppVer "0.0.0"
#endif
#ifndef StageDir
  #define StageDir "stage"
#endif
#ifndef OutDir
  #define OutDir ".."
#endif
#ifndef AppNum
  #define AppNum "0.0.0"
#endif
#ifdef TestMode
  ; a throw-away copy of the setup for testing (other name, id, file type and registry names: it does not touch a real M-Track3r install)
  #define AppName "M-Track3r Test"
  #define AppGuid "{{3F6C84EB-2253-4686-B648-B30F154A3861}"
  #define ProgId "MTrack3rTest.Song"
  #define SongExt ".tkrtest"
  #define OldName "M-Track3rTestOld"
  #define OlderName "M-Track3rTestOlder"
#else
  #define AppName "M-Track3r"
  #define AppGuid "{{3F6C84EB-2253-4686-B648-B30F154A3860}"
  #define ProgId "MTrack3r.Song"
  #define SongExt ".tkr"
  #define OldName "M-Track3r"
  #define OlderName "Madtrack3r"
#endif
; the same name as APP_COMPANY in CMakeLists.txt (with a code-signing certificate: the name on the certificate)
#define Company "M-Track3r"

[Setup]
AppId={#AppGuid}
AppName={#AppName}
AppVersion={#AppVer}
AppVerName={#AppName} {#AppVer}
AppPublisher={#Company}
AppCopyright=Copyright (c) {#Company}
VersionInfoVersion={#AppNum}.0
VersionInfoCompany={#Company}
VersionInfoDescription={#AppName} setup
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVer}
DefaultDirName={code:GetDefaultDir}
DisableProgramGroupPage=yes
DisableWelcomePage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename={#AppName}-{#AppVer}-Setup
SetupIconFile=M-Track3r.ico
UninstallDisplayIcon={app}\M-Track3r.exe
UninstallDisplayName={#AppName} {#AppVer}
Compression=lzma2/ultra64
LZMANumFastBytes=273
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes
#ifdef Sign
SignTool=mtrack3r
SignedUninstaller=yes
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
ConfirmUninstall=Remove %1 from this computer?%n%n(Your songs and settings are kept.)

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#StageDir}\M-Track3r.exe";            DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\M-Track3r-Bridge32.exe";   DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\steam_api64.dll";          DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\manual.html";              DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\README.txt";               DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\THIRD_PARTY_NOTICES.txt";  DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\M-Track3r.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}";  Filename: "{app}\M-Track3r.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
; a double-click on a .tkr song opens it in M-Track3r (per-user association; HKA is HKCU here)
Root: HKA; Subkey: "Software\Classes\{#SongExt}";                          ValueType: string; ValueName: ""; ValueData: "{#ProgId}"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\{#ProgId}";                            ValueType: string; ValueName: ""; ValueData: "M-Track3r song"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\{#ProgId}\DefaultIcon";                ValueType: string; ValueName: ""; ValueData: """{app}\M-Track3r.exe"",0"
Root: HKA; Subkey: "Software\Classes\{#ProgId}\shell\open\command";         ValueType: string; ValueName: ""; ValueData: """{app}\M-Track3r.exe"" ""%1"""

[InstallDelete]
; what the earlier (PowerShell) installers and the old name (Madtrack3r) left behind: songs and settings are not touched
Type: files; Name: "{app}\Madtrack3r.exe"
Type: files; Name: "{app}\uninstall.ps1"
Type: files; Name: "{autoprograms}\Madtrack3r.lnk"
Type: files; Name: "{autodesktop}\Madtrack3r.lnk"

[Run]
Filename: "{app}\M-Track3r.exe"; Description: "Start {#AppName} now"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
const
  OldKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#OldName}';
  OlderKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#OlderName}';

// the folder of an earlier install made by the PowerShell installer (an update stays where it is); else %LOCALAPPDATA%\Programs\M-Track3r
function GetDefaultDir(Param: String): String;
var
  S: String;
begin
  Result := ExpandConstant('{userpf}\{#AppName}');
  if RegQueryStringValue(HKCU, OlderKey, 'InstallLocation', S) and (S <> '') then Result := S;
  if RegQueryStringValue(HKCU, OldKey, 'InstallLocation', S) and (S <> '') then Result := S;
end;

// the Uninstall entries of the PowerShell installers would show a second M-Track3r in Settings > Apps: this setup has its own
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
  begin
    RegDeleteKeyIncludingSubkeys(HKCU, OldKey);
    RegDeleteKeyIncludingSubkeys(HKCU, OlderKey);
  end;
end;
