; Windows installer for LiyanaSekara, compiled with Inno Setup by
; .github/workflows/release.yml on a tag.
;
; Everything it installs is staged in dist\ by that workflow: the hook host, the
; text service that gives the keyboard its name and icon, the brand icon itself,
; and the script that writes the language-list entry.
;
; The installer runs elevated because two things sit outside the user's profile:
; the install folder and the text service registration, which lives in HKLM. The
; language list is per-user, so it is left to enable-input.ps1, which runs as the
; installing user and keeps its own backup.
;
; One icon file next to both executables is deliberate: the hook reads it for the
; tray, and the text service points its profile icon at it from its own folder.
;
; The tray host updates the app in place by downloading this installer and
; running it with /SILENT, so both modes are kept in mind below: the wizard the
; user sees on a manual install, and the quiet path an update takes.

#define MyAppName "LiyanaSekara"
#define MyAppExeName "liyanasekara-hook.exe"
#define MyAppPublisher "LiyanaSekara"
#define MyAppUrl "https://github.com/harishoke/liyanasekara"
#define MyAppId "{{B7E4D1C9-3A2F-4E58-9C61-7D2A5F8B0E34}"

#ifndef MyAppVersion
  #define MyAppVersion "0.0.0"
#endif

; "x64" still works but warns on Inno 6.3 and later, which renamed it. The guard
; keeps one script usable both on a runner that ships an older compiler and on a
; developer machine that has a newer one.
#if VER >= EncodeVer(6, 3, 0, 0)
  #define Arch "x64compatible"
#else
  #define Arch "x64"
#endif

#define DistDir "..\..\..\dist"
#define BrandDir "..\..\..\assets\brand"
; A literal path, not {#BrandDir}: a define that nests another define is not
; re-expanded when SetupIconFile reads it, and the compile fails looking for a
; file literally named "{#BrandDir}\liyanasekara.ico".
#define IconFile "..\..\..\assets\brand\liyanasekara.ico"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppUrl}
AppSupportURL={#MyAppUrl}/issues
AppUpdatesURL={#MyAppUrl}/releases
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=..\..\..\installer-out
OutputBaseFilename={#MyAppName}-{#MyAppVersion}-setup
SetupIconFile={#IconFile}
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
WizardImageFile={#BrandDir}\installer\wizard-large.png
WizardSmallImageFile={#BrandDir}\installer\wizard-small.png
PrivilegesRequired=admin
ArchitecturesAllowed={#Arch}
ArchitecturesInstallIn64BitMode={#Arch}
MinVersion=10.0
SetupLogging=yes
; Restart Manager does the closing on an interactive install: the user sees
; the standard "applications are using files" page and confirms. A silent run
; (an in-app update) has nobody to ask, so PrepareToInstall stops the same
; processes quietly there instead.
CloseApplications=yes
RestartApplications=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
; The product pages stay in English, matching the rest of the app's interface;
; only the wording is tailored, the strings themselves are the compiler's.
WelcomeLabel1=LiyanaSekara Setup
WelcomeLabel2=This will install [name/ver] on your computer.%n%nChoose Sinhala with Win+Space and any keyboard types Sinhala; Ctrl+Alt+L or a double tap of Shift switches a single word back to English.%n%nIt is recommended that you close all other applications before continuing.%n%nClick Next to continue.
FinishedHeadingLabel=LiyanaSekara installed
FinishedLabel=Setup has finished installing [name/ver] on this computer.%n%nChoose Sinhala with Win+Space to start typing. The tray icon shows the state and checks for updates.

[Tasks]
Name: "startup"; Description: "Start LiyanaSekara when I sign in (recommended)"; GroupDescription: "Startup:"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#DistDir}\liyanasekara-hook.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara.ico"; DestDir: "{app}"; Flags: ignoreversion
; restartreplace: a text service DLL gets mapped into every app that hosted it,
; and one of them may refuse to close during an update. Better a reboot-time
; swap than a failed upgrade.
Source: "{#DistDir}\tip_x64.dll"; DestDir: "{app}"; Flags: ignoreversion restartreplace
Source: "{#DistDir}\enable-input.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
; The executables carry no embedded icon (the toolchain here has no rc.exe),
; so every shortcut points its icon at the brand file beside them.
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\LiyanaSekara Settings"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--settings"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon; IconFilename: "{app}\liyanasekara.ico"
Name: "{commonstartup}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: startup; IconFilename: "{app}\liyanasekara.ico"

[Run]
; The service has to be registered before the language list can name it, so this
; order matters. {sys} is System32 because the install is 64-bit.
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\tip_x64.dll"""; StatusMsg: "Registering the LiyanaSekara keyboard..."; Flags: runhidden waituntilterminated
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -NoRegister -TipDll ""{app}\tip_x64.dll"""; StatusMsg: "Adding LiyanaSekara to the language list..."; Flags: runhidden waituntilterminated
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
; A silent run is an update the tray host downloaded and launched: the old
; process was stopped below, so the new one starts again here, as the user.
; ctfmon is deliberately not restarted: it regenerates itself when Windows
; next needs the input stack, and launching it from here asks for elevation
; (error 740), which turned an update into a failed install.
Filename: "{app}\{#MyAppExeName}"; Flags: nowait runasoriginaluser skipifnotsilent

[UninstallRun]
; Drop the language entry first: after the DLL is gone the entry would name a
; keyboard that no longer exists.
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -Remove -NoRegister"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveLanguageEntry"
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\tip_x64.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregisterKeyboard"

[Code]
{ The hook is a single running process; it holds its executable open, so an
  upgrade would fail to replace it. Stopping it is also what the user expects
  during an install, and it is what an in-app update depends on. }
procedure StopHook();
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM {#MyAppExeName} /F', '',
       SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

{ The text service DLL is mapped into ctfmon and every TSF-aware application
  that hosted it, which is what made an upgrade collide with the previous
  version. ctfmon is the one that reliably holds the file on this machine, and
  it is started again in [Run] once the new DLL is in place. Only an upgrade
  needs this - a first install has no old DLL for anyone to hold. }
procedure StopTsfHost();
var
  ResultCode: Integer;
begin
  if FileExists(ExpandConstant('{app}\tip_x64.dll')) then
    Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM ctfmon.exe /F', '',
         SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  { An interactive install leaves everything running, so Restart Manager gets
    to ask the user which applications to close - silently killing programs
    a user did not agree to close is not the Windows way. A silent run is an
    in-app update: nobody is there to answer, so the hook and the DLL host
    are stopped here and restarted by [Run]. }
  if WizardSilent() then begin
    StopHook();
    StopTsfHost();
  end;
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    StopHook();
end;
