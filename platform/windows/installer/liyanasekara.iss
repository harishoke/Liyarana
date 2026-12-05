; Windows installer for LiyanaSekara, compiled with Inno Setup by
; .github/workflows/release.yml on a tag.
;
; Everything it installs is staged in dist\ by that workflow: the hook host,
; the TSF profile DLL and icon, and the script that writes the language-list
; entry. The TSF profile supplies the branded name and icon in Win+Space.
;
; The installer runs elevated because the install folder sits outside the user's
; profile. The language list is per-user, so it is left to enable-input.ps1,
; which runs as the installing user and keeps its own backup.
;
; One icon file next to the executable is deliberate: the hook reads it for the
; tray.
;
; In-app updates run this same interactive setup so the user can choose whether
; other Sinhala input methods stay in their language list.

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
CloseApplications=yes
CloseApplicationsFilter={#MyAppExeName},unins000.exe,ctfmon.exe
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
Name: "clean_sinhala"; Description: "Remove other Sinhala keyboard methods from my Sinhala options (recommended)"; GroupDescription: "Sinhala input methods:"
Name: "remove_system_sinhala"; Description: "Remove the Wij 9 and Helakuru layouts for all users (backed up and restored on uninstall)"; GroupDescription: "System-wide keyboard layouts:"; Flags: unchecked

[Files]
Source: "{#DistDir}\liyanasekara-hook.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara-settings.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\enable-input.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\liyanasekara-profile.exe"; DestDir: "{app}"; Flags: ignoreversion
; This path is unique per app version; don't overwrite a loaded DLL during a same-version reinstall.
Source: "{#DistDir}\tip_x64.dll"; DestDir: "{app}\tsf\{#MyAppVersion}"; Flags: onlyifdoesntexist
Source: "{#DistDir}\liyanasekara.ico"; DestDir: "{app}\tsf\{#MyAppVersion}"; Flags: ignoreversion

[Icons]
; The executables carry no embedded icon (the toolchain here has no rc.exe),
; so every shortcut points its icon at the brand file beside them.
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\LiyanaSekara Settings"; Filename: "{app}\liyanasekara-settings.exe"; IconFilename: "{app}\liyanasekara.ico"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon; IconFilename: "{app}\liyanasekara.ico"
Name: "{commonstartup}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: startup; IconFilename: "{app}\liyanasekara.ico"

[Run]
; Register the versioned DLL so a running app can finish using the previous
; version without blocking this update. The profile's icon ships beside it.
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\tsf\{#MyAppVersion}\tip_x64.dll"""; StatusMsg: "Registering the LiyanaSekara keyboard..."; Flags: runhidden waituntilterminated
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -NoRegister -TipDll ""{app}\tsf\{#MyAppVersion}\tip_x64.dll"" -ProfileTool ""{app}\liyanasekara-profile.exe"" -CleanSinhala"; StatusMsg: "Updating Sinhala input options..."; Flags: runhidden waituntilterminated runasoriginaluser; Check: WizardIsTaskSelected('clean_sinhala')
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -NoRegister -TipDll ""{app}\tsf\{#MyAppVersion}\tip_x64.dll"" -ProfileTool ""{app}\liyanasekara-profile.exe"" -KeepExistingSinhala"; StatusMsg: "Updating Sinhala input options..."; Flags: runhidden waituntilterminated runasoriginaluser; Check: not WizardIsTaskSelected('clean_sinhala')
Filename: "{sys}\ctfmon.exe"; Flags: runhidden nowait runasoriginaluser
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
Filename: "{app}\{#MyAppExeName}"; Flags: nowait runasoriginaluser skipifnotsilent

[UninstallRun]
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\enable-input.ps1"" -Remove -NoRegister"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveLanguageEntry"
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\tsf\{#MyAppVersion}\tip_x64.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregisterTextService"

[Code]
const
  MachineLayoutBackupDir = '{commonappdata}\LiyanaSekara\KeyboardLayouts';

{ The hook and ctfmon are stopped before setup updates the input profile. }
procedure StopHook();
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM {#MyAppExeName} /F', '',
       SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

procedure RemoveRetiredLayoutEntry();
begin
  RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Keyboard Layouts\A001045B');
  RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Keyboard Layouts\E7A1045B');
  RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Keyboard Layouts\b000045b');
end;

function MachineLayoutKey(const LayoutId: String): String;
begin
  Result := 'SYSTEM\CurrentControlSet\Control\Keyboard Layouts\' + LayoutId;
end;

function MachineLayoutBackupFile(const LayoutId: String): String;
begin
  Result := ExpandConstant(MachineLayoutBackupDir + '\' + LayoutId + '.reg');
end;

function BackupAndRemoveMachineLayout(const LayoutId: String): Boolean;
var
  Key: String;
  BackupFile: String;
  ResultCode: Integer;
begin
  Result := True;
  Key := MachineLayoutKey(LayoutId);
  if not RegKeyExists(HKEY_LOCAL_MACHINE, Key) then
    exit;

  BackupFile := MachineLayoutBackupFile(LayoutId);
  if not ForceDirectories(ExtractFileDir(BackupFile)) then begin
    Log('Could not create machine-layout backup directory: ' + ExtractFileDir(BackupFile));
    Result := False;
    exit;
  end;
  if not Exec(ExpandConstant('{sys}\reg.exe'),
              'export "HKLM\' + Key + '" "' + BackupFile + '" /y',
              '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then begin
    Log('Could not back up machine keyboard layout ' + LayoutId);
    Result := False;
    exit;
  end;
  Result := RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE, Key);
  if not Result then
    Log('Could not remove machine keyboard layout ' + LayoutId);
end;

function RestoreMachineLayout(const LayoutId: String): Boolean;
var
  Key: String;
  BackupFile: String;
  ResultCode: Integer;
begin
  Result := True;
  Key := MachineLayoutKey(LayoutId);
  BackupFile := MachineLayoutBackupFile(LayoutId);
  if not FileExists(BackupFile) then
    exit;

  if RegKeyExists(HKEY_LOCAL_MACHINE, Key) and
     not RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE, Key) then begin
    Log('Could not replace machine keyboard layout ' + LayoutId);
    Result := False;
    exit;
  end;
  if not Exec(ExpandConstant('{sys}\reg.exe'), 'import "' + BackupFile + '"',
              '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then begin
    Log('Could not restore machine keyboard layout ' + LayoutId +
        ' from ' + BackupFile);
    Result := False;
    exit;
  end;
  if not DeleteFile(BackupFile) then
    Log('Could not remove restored machine keyboard layout backup: ' + BackupFile);
end;

function RestoreMachineKeyboardLayouts: Boolean;
var
  SinhalaRestored: Boolean;
  Wij9Restored: Boolean;
  HelakuruRestored: Boolean;
begin
  SinhalaRestored := RestoreMachineLayout('0000045b');
  Wij9Restored := RestoreMachineLayout('0001045b');
  HelakuruRestored := RestoreMachineLayout('a000045b');
  Result := SinhalaRestored and Wij9Restored and HelakuruRestored;
  if Result then
    RemoveDir(ExpandConstant(MachineLayoutBackupDir));
end;

{ Windows' own Sinhala layout is kept, and restored if an earlier version removed
  it. The Sinhala language needs it as the base the branded profile rides on:
  without it the language has no keyboard layout at all, Win+Space leaves the
  thread in the language it came from, and nothing types Sinhala. Only the two
  extra third-party keyboards are taken out - each with its own backup. }
function RemoveMachineKeyboardLayouts: Boolean;
begin
  Result := RestoreMachineLayout('0000045b');
  if Result then
    Result := BackupAndRemoveMachineLayout('0001045b');
  if Result then
    Result := BackupAndRemoveMachineLayout('a000045b');
  if not Result then
    RestoreMachineKeyboardLayouts;
end;

function StopCtfmon(): Boolean;
var
  ResultCode: Integer;
begin
  Result := Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -Command "$ErrorActionPreference=''Stop''; Get-Process ctfmon -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }"',
    '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and (ResultCode = 0);
end;

function UnregisterExistingTextService(): Boolean;
var
  ResultCode: Integer;
  ExistingDll: String;
  Key: String;
begin
  Result := True;
  Key := 'SOFTWARE\Classes\CLSID\{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}\InprocServer32';
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE, Key, '', ExistingDll) then
    exit;
  Result := Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s /u "' + ExistingDll + '"',
    '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and (ResultCode = 0);
  if Result and (Pos(Lowercase(ExpandConstant('{app}') + '\'),
                     Lowercase(ExistingDll)) = 1) then
    DeleteFile(ExistingDll);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopHook();
  if not StopCtfmon() then begin
    Result := 'Could not refresh the Windows text-input host. Close LiyanaSekara setup and try again.';
    exit;
  end;
  if not UnregisterExistingTextService() then begin
    Result := 'Could not unregister the previous LiyanaSekara keyboard profile.';
    exit;
  end;
  RemoveRetiredLayoutEntry();
  if WizardIsTaskSelected('remove_system_sinhala') then begin
    if not RemoveMachineKeyboardLayouts() then begin
      Result := 'Could not safely remove the selected system-wide keyboard layouts. ' +
        'The backup is kept under ProgramData\LiyanaSekara\KeyboardLayouts.';
      exit;
    end;
  end else if not RestoreMachineKeyboardLayouts() then begin
    Result := 'Could not restore the backed-up system-wide keyboard layouts. ' +
      'Check ProgramData\LiyanaSekara\KeyboardLayouts and retry setup.';
    exit;
  end;
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    StopHook();
    RemoveRetiredLayoutEntry();
    if not RestoreMachineKeyboardLayouts() then
      MsgBox('Could not restore the backed-up system-wide keyboard layouts. ' +
        'The backup is kept under ProgramData\LiyanaSekara\KeyboardLayouts.',
        mbError, MB_OK);
  end;
end;
