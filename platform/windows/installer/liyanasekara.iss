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
#define IconFile "..\..\..\assets\brand\liyanasekara.ico"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppUrl}
AppSupportURL={#MyAppUrl}/issues
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=..\..\..\installer-out
OutputBaseFilename={#MyAppName}-{#MyAppVersion}-setup
SetupIconFile={#IconFile}
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed={#Arch}
ArchitecturesInstallIn64BitMode={#Arch}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "startup"; Description: "Start LiyanaSekara when I sign in"; GroupDescription: "Startup:"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#DistDir}\liyanasekara-hook.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\tip_x64.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\enable-input.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon
Name: "{commonstartup}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: startup

[Run]
; The service has to be registered before the language list can name it, so this
; order matters. {sys} is System32 because the install is 64-bit.
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\tip_x64.dll"""; StatusMsg: "Registering the LiyanaSekara keyboard..."; Flags: runhidden waituntilterminated
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -NoRegister -TipDll ""{app}\tip_x64.dll"""; StatusMsg: "Adding LiyanaSekara to the language list..."; Flags: runhidden waituntilterminated
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
; Drop the language entry first: after the DLL is gone the entry would name a
; keyboard that no longer exists.
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -Remove -NoRegister"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveLanguageEntry"
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\tip_x64.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregisterKeyboard"

[Code]
{ The hook is a single running process; it holds its executable open, so an
  upgrade would fail to replace it. Stopping it is also what the user expects
  during an install. }
procedure StopHook();
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM {#MyAppExeName} /F', '',
       SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopHook();
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    StopHook();
end;
