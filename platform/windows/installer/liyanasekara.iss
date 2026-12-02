; Windows installer for LiyanaSekara, compiled with Inno Setup by
; .github/workflows/release.yml on a tag.
;
; Everything it installs is staged in dist\ by that workflow: the hook host, the
; brand icon, and the script that writes the language-list entry.
;
; The keyboard identity is Windows' own Sinhala layout, KLID 0000045b, which
; enable-input.ps1 puts in the user's language list as the language's one input
; method. Nothing is invented and nothing is substituted: a substituted layout
; is how the switcher comes to list the SAME keyboard twice ("Sinhala, US
; keyboard" and "Sinhala, Sinhala keyboard"), and the hook does not need it -
; it decides every character itself and injects it as a Unicode event. An
; earlier version registered a TSF text service and defined a layout of its own
; named "LiyanaSekara", and both are input methods in their own right - which
; is exactly how a language ends up offering a second keyboard. The installer
; sweeps all of it: it unregisters and deletes the old service DLL, removes the
; retired layout's HKLM entry, and the script sweeps every substitute entry
; these designs ever wrote.
;
; The installer runs elevated because the install folder sits outside the user's
; profile. The language list is per-user, so it is left to enable-input.ps1,
; which runs as the installing user and keeps its own backup.
;
; One icon file next to the executable is deliberate: the hook reads it for the
; tray.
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
WizardImageFile={#BrandDir}\installer\wizard-large.bmp
WizardSmallImageFile={#BrandDir}\installer\wizard-small.bmp
PrivilegesRequired=admin
ArchitecturesAllowed={#Arch}
ArchitecturesInstallIn64BitMode={#Arch}
MinVersion=10.0
SetupLogging=yes
; Restart Manager never has more than our own executable to close: the files
; being replaced are the hook, the icon and a script. An earlier version shipped
; a text service DLL, which Windows maps into every application that used it -
; that is what made an update ask to close everything the user had open. The
; filter names only our own executables, and nothing is restarted afterwards:
; the hook is started by its own [Run] entry.
CloseApplications=yes
CloseApplicationsFilter={#MyAppExeName},unins000.exe
RestartApplications=no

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
Source: "{#DistDir}\liyanasekara-settings.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\enable-input.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
; The executables carry no embedded icon (the toolchain here has no rc.exe),
; so every shortcut points its icon at the brand file beside them.
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\LiyanaSekara Settings"; Filename: "{app}\liyanasekara-settings.exe"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon; IconFilename: "{app}\liyanasekara.ico"
Name: "{commonstartup}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: startup; IconFilename: "{app}\liyanasekara.ico"

[Run]
; The layout entry is written in PrepareToInstall, so the language list can name
; it here. {sys} is System32 because the install is 64-bit.
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"""; StatusMsg: "Adding LiyanaSekara to the language list..."; Flags: runhidden waituntilterminated
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
; A silent run is an update the tray host downloaded and launched: the old
; process was stopped below, so the new one starts again here, as the user.
Filename: "{app}\{#MyAppExeName}"; Flags: nowait runasoriginaluser skipifnotsilent

[UninstallRun]
; Drop the language entry first: after the layout is gone the entry would name a
; keyboard that no longer exists.
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -Remove"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveLanguageEntry"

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

{ The keyboard identity is Windows' own Sinhala layout, which the per-user script
  puts in the language list. Nothing machine-wide is written for it, and nothing
  private is left behind: an earlier version defined a layout of its own named
  "LiyanaSekara", and an id the system does not already know is one of the
  ways a language ends up offering a second keyboard. The entry goes with the
  registration that made it. }
procedure RemoveRetiredLayoutEntry();
begin
  RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Keyboard Layouts\b000045b');
end;

{ An earlier version shipped a TSF text service. Its CLSID was itself an input
  method - the extra keyboard in the switcher - and its DLL is mapped into
  ctfmon and every application that hosted it, which is why an update used to
  stop the world. The registration goes first, and that alone is what made an
  upgrade ask to close everything. The file goes next when nothing holds it
  mapped; when ctfmon still does, it stays until the folder is removed, with no
  registration pointing at it any more. }
procedure RemoveOldTextService();
var
  ResultCode: Integer;
  Dll: String;
begin
  Dll := ExpandConstant('{app}\tip_x64.dll');
  if not FileExists(Dll) then
    exit;
  Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s /u "' + Dll + '"', '',
       SW_HIDE, ewWaitUntilTerminated, ResultCode);
  DeleteFile(Dll);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  { An interactive install leaves everything running, so Restart Manager gets
    to ask the user about the one process it needs - the hook itself, per the
    filter in [Setup]. A silent run is an in-app update: nobody is there to
    answer, so the hook is stopped here and restarted by [Run]. }
  if WizardSilent() then begin
    StopHook();
  end;
  RemoveOldTextService();
  RemoveRetiredLayoutEntry();
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    StopHook();
    RemoveOldTextService();
    RemoveRetiredLayoutEntry();
  end;
end;
