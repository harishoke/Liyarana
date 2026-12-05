# Installs LiyanaSekara's setup silently with the default keyboard-cleanup task
# selected and checks what the machine is left with: the files, language list, tray
# host, the settings window, typing, and finally the uninstall.
#
# This is the one description of "the software works when installed", and three
# places run it:
#
#   .github/workflows/ci.yml      every push, on a runner nobody is looking at
#   .github/workflows/release.yml before the release is published, against the
#                                 installer that is about to be attached, and
#                                 again after it, against the asset users fetch
#   tests/sandbox/run-tests.ps1   on a machine whose desktop must not be
#                                 disturbed, inside a throwaway Windows
#
# Nothing here waits for a click: the installer runs with /SILENT, selecting the
# cleanup task's recommended default. The settings
# window is started and closed from the script, and the typing test drives a
# window of its own with SendInput. On a runner the whole run is invisible; in
# the sandbox it happens in the sandbox's own session.
#
#   .\verify-install.ps1 -Installer C:\dist\LiyanaSekara-0.6.0-setup.exe `
#                        -TypingExe C:\build\typing_e2e.exe
#
# Every check prints "  ok: ..." or "  FAIL: ... -- reason". The last line is
# "RESULT: PASS" or "RESULT: FAIL", and the exit code agrees with it.

[CmdletBinding()]
param(
    # The setup to install. Whatever produced it - ci, a release build, a tag.
    [Parameter(Mandatory = $true)]
    [string] $Installer,

    # typing_e2e.exe from platform\windows\hook\test. Without it the typing
    # step is skipped and said so; with it, the installed hook is proven to
    # turn keystrokes into Sinhala on the machine.
    [string] $TypingExe = '',

    # The Singlish corpus to type, from tests\typing_test.md through
    # tests\e2e\extract-typing-corpus.ps1. Given, the typing run uses fast
    # human-like pacing and types it instead of the built-in phrases.
    [string] $TypingCorpus = '',

    # registrar.exe from platform\windows\registrar. Given, the run also prints
    # what the language switcher draws - the profile enumeration, which is not
    # the same thing as the language list - and verifies the branded TSF profile.
    [string] $Registrar = '',

    # Leave the install in place instead of uninstalling at the end. The
    # sandbox keeps it off so its session cannot hold a file the uninstaller
    # needs to remove mid-run; nobody want that on a runner either.
    [switch] $SkipUninstall,

    # A second copy of the report, appended, for the sandbox's share folder.
    [string] $ResultsFile = '',

    # Exercise the unchecked installer option and verify that a pre-existing
    # Windows Sinhala keyboard remains in the current user's list.
    [switch] $KeepExistingSinhala,

    # Exercise the separate system-wide option and verify backup restoration
    # during uninstall.
    [switch] $RemoveSystemSinhala
)

$ErrorActionPreference = 'Continue'
$script:Pass = $true
$app = Join-Path $env:ProgramFiles 'LiyanaSekara'
$clsid = '{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}'
$profileGuid = '{6E1B9A40-2C77-4B0E-8F51-9A3C5D2E7B10}'
$stockLayoutId = '0000045b'
$prototypeLayoutId = 'e7a1045b'
$brandedTip = '045B:' + $clsid + $profileGuid
$legacyLayoutId = 'a001045b'
$legacyLayoutKey = 'HKLM:\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\' + $legacyLayoutId
$prototypeLayoutKey = 'HKLM:\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\' + $prototypeLayoutId
$systemLayoutIds = @('0000045b', '0001045b', 'a000045b')
# The stock Sinhala layout is the base the Sinhala language rides on, so the
# system-wide option keeps it and only the two extra keyboards go.
$removedLayoutIds = @('0001045b', 'a000045b')
$systemLayoutRoot = 'HKLM:\SYSTEM\CurrentControlSet\Control\Keyboard Layouts'
$systemLayoutState = @{}

function Get-SystemLayoutSnapshot([string] $layoutId) {
    $path = Join-Path $systemLayoutRoot $layoutId
    if (-not (Test-Path $path)) { return $null }

    $key = Get-Item $path
    $values = [ordered]@{}
    foreach ($name in @($key.GetValueNames() | Sort-Object)) {
        $values[$name] = [ordered]@{
            Kind = $key.GetValueKind($name).ToString()
            Value = $key.GetValue(
                $name,
                $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames
            )
        }
    }

    $children = [ordered]@{}
    foreach ($name in @($key.GetSubKeyNames() | Sort-Object)) {
        $children[$name] = Get-SystemLayoutSnapshot ($layoutId + '\' + $name)
    }
    return ConvertTo-Json -InputObject ([ordered]@{
        Values = $values
        Children = $children
    }) -Compress -Depth 10
}

foreach ($layoutId in $systemLayoutIds) {
    $systemLayoutState[$layoutId] = Get-SystemLayoutSnapshot $layoutId
}

function Line($text) {
    Write-Output $text
    if ($ResultsFile) {
        Add-Content -Path $ResultsFile -Value $text -Encoding UTF8
    }
}

function Step($text) {
    Line $text
}

function Check($what, $ok, $detail) {
    if ($ok) {
        Line ('  ok: ' + $what)
    } else {
        $script:Pass = $false
        Line ('  FAIL: ' + $what + ' -- ' + $detail)
    }
}

function Tail($path, $count) {
    if (-not (Test-Path $path)) {
        return @('(no file)')
    }
    return @(Get-Content $path -Tail $count -Encoding UTF8)
}

# Get-WinUserLanguageList marshals a WinRT argument that a session with no
# interactive desktop cannot supply - it throws "Cannot marshal 'parameter #2'"
# on a runner - and a check that cannot run is worse than none. The same list
# lives under User Profile, which is what the language bar reads: "Languages"
# holds the tags, and each tag has a subkey of its own whose values are named
# after the keyboards the language carries ("045B:A001045B" beside
# CachedLanguageName and the other bookkeeping). The API is used where it
# answers, the registry otherwise, and the step says which one answered.
function SinhalaFromRegistry() {
    $profile = 'HKCU:\Control Panel\International\User Profile'
    if (-not (Test-Path $profile)) {
        return @()
    }
    $languages = @((Get-Item $profile).GetValue('Languages'))
    $entries = @()
    foreach ($tag in $languages) {
        if ($tag -ne 'si') {
            continue
        }
        $tips = @()
        $languageKey = Join-Path $profile $tag
        if (Test-Path $languageKey) {
            $tips = @((Get-Item $languageKey).GetValueNames() | Where-Object { $_ -match '^[0-9A-Fa-f]{4}:' })
        }
        $entries += [pscustomobject]@{ LanguageTag = 'si'; InputMethodTips = $tips }
    }
    return $entries
}

function SinhalaEntries() {
    $script:LanguageListSource = 'language-list registry'
    return @(SinhalaFromRegistry)
}

function SeedSinhalaLayout {
    # Set-WinUserLanguageList is the call that cannot be marshalled on a runner,
    # so the seed is written where the language bar reads it: the Languages value
    # and a per-language key whose value names are the keyboards the language
    # carries. A desktop session keeps the API, which is the same list.
    $profile = 'HKCU:\Control Panel\International\User Profile'
    $languages = @((Get-Item $profile).GetValue('Languages'))
    if (-not ($languages -contains 'si')) {
        $languages += 'si'
        New-ItemProperty -Path $profile -Name 'Languages' -PropertyType MultiString `
            -Value $languages -Force | Out-Null
    }
    $languageKey = Join-Path $profile 'si'
    if (-not (Test-Path $languageKey)) {
        New-Item -Path $languageKey -Force | Out-Null
    }
    if (-not ((Get-Item $languageKey).GetValueNames() -contains '045B:0000045b')) {
        New-ItemProperty -Path $languageKey -Name '045B:0000045b' -PropertyType DWord `
            -Value 1 -Force | Out-Null
    }
    $seeded = @(SinhalaFromRegistry)
    if ($seeded.Count -ne 1 -or $seeded[0].InputMethodTips -notcontains '045B:0000045b') {
        throw 'Could not seed the Windows Sinhala keyboard for the installer test.'
    }
}

if (-not (Test-Path $Installer)) {
    Line ('FAIL: no installer at ' + $Installer)
    Line 'RESULT: FAIL'
    exit 1
}
$installerPath = (Resolve-Path $Installer).Path
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Line 'FAIL: run this installer test from an elevated PowerShell session'
    Line 'RESULT: FAIL'
    exit 1
}

# The log is append-only across runs; it starts empty here so "hook ready" can
# only be this run's line.
$liyanaLocal = Join-Path $env:LOCALAPPDATA 'LiyanaSekara'
$hookLog = Join-Path $liyanaLocal 'hook.log'
$settingsLog = Join-Path $liyanaLocal 'settings.log'
Remove-Item $hookLog, $settingsLog -ErrorAction SilentlyContinue

# ---------------------------------------------------------------- 1. install
Step ('installing ' + (Split-Path -Leaf $installerPath) + ' silently')
try {
    SeedSinhalaLayout
    Step 'seeded the current user with the Windows Sinhala keyboard'
} catch {
    Check 'the Windows Sinhala keyboard test precondition' $false $_.Exception.Message
}
$installArgs = @('/SILENT', '/SUPPRESSMSGBOXES', '/NORESTART')
$tasks = @('startup')
if ($KeepExistingSinhala) {
    $tasks += '!clean_sinhala'
} else {
    $tasks += 'clean_sinhala'
}
$tasks += $(if ($RemoveSystemSinhala) { 'remove_system_sinhala' } else { '!remove_system_sinhala' })
$installArgs += ('/TASKS=' + ($tasks -join ','))
$install = Start-Process -FilePath $installerPath `
    -ArgumentList $installArgs -PassThru
$waited = 0
while (-not $install.HasExited -and $waited -lt 180) {
    Start-Sleep -Seconds 2
    $waited += 2
}
if (-not $install.HasExited) {
    Stop-Process -Id $install.Id -Force -ErrorAction SilentlyContinue
    Check 'the installer finished silently' $false ('still running after ' + $waited + 's; a dialog may be waiting')
} else {
    $install.Refresh()
    Check 'the installer finished silently' $true ''
    Check 'the installer exited zero' ($install.ExitCode -eq 0) ('exit code ' + $install.ExitCode)
}
Start-Sleep -Seconds 3

foreach ($layoutId in $systemLayoutIds) {
    $path = Join-Path $systemLayoutRoot $layoutId
    if ($RemoveSystemSinhala -and $removedLayoutIds -contains $layoutId) {
        Check ("system-wide layout removed: " + $layoutId) (-not (Test-Path $path)) $path
    } elseif ($RemoveSystemSinhala) {
        Check ("the stock Sinhala layout is kept: " + $layoutId) (Test-Path $path) $path
    } else {
        Check ("system-wide layout preserved: " + $layoutId) ((Get-SystemLayoutSnapshot $layoutId) -ceq $systemLayoutState[$layoutId]) $path
    }
}

foreach ($name in @('liyanasekara-hook.exe', 'liyanasekara-settings.exe',
                    'liyanasekara.ico', 'enable-input.ps1', 'liyanasekara-profile.exe',
                    'unins000.exe')) {
    Check ('installed: ' + $name) (Test-Path (Join-Path $app $name)) ('missing from ' + $app)
}
$tipDlls = @()
$tipFolder = Join-Path $app 'tsf'
if (Test-Path $tipFolder) {
    $tipDlls = @(Get-ChildItem $tipFolder -Filter 'tip_x64.dll' -Recurse -ErrorAction SilentlyContinue)
}
$tipDll = $null
$expectedIcon = ''
if ($tipDlls.Count -eq 1) { $tipDll = $tipDlls[0] }
Check 'the versioned TSF service DLL is installed' ($tipDlls.Count -eq 1) ('found ' + $tipDlls.Count + ' DLLs')
if ($null -ne $tipDll) {
    $expectedIcon = Join-Path $tipDll.DirectoryName 'liyanasekara.ico'
    Check 'the branded profile icon is beside the TSF DLL' (Test-Path $expectedIcon) $tipDll.DirectoryName
}

# ------------------------------------------------------- 2. language identity
$si = @(SinhalaEntries)
Step ('from the ' + $script:LanguageListSource + ':')
Check 'the Sinhala language exists once' ($si.Count -eq 1) ('si entries: ' + $si.Count)
if ($si.Count -ge 1) {
    $tips = @($si[0].InputMethodTips)
    foreach ($tip in $tips) {
        Step ('  tip: ' + $tip)
    }
    Check 'the branded LiyanaSekara profile is present' ($tips -contains $brandedTip) ($tips -join ', ')
    if ($KeepExistingSinhala) {
        Check 'the unchecked cleanup option preserves the Windows Sinhala keyboard' ($tips -contains ('045B:' + $stockLayoutId)) ($tips -join ', ')
    } else {
        Check 'the selected cleanup option removes other Sinhala keyboards' ($tips.Count -eq 1) ($tips -join ', ')
    }
}

$substitutes = Get-Item 'HKCU:\Keyboard Layout\Substitutes' -ErrorAction SilentlyContinue
$leftover = @()
if ($null -ne $substitutes) {
    $leftover = @($substitutes.Property | Where-Object {
        $_ -match ('^(?i)(b000045b|' + $legacyLayoutId + '|' + $prototypeLayoutId + ')$')
    })
}
Check 'no retired product substitute entries remain' ($leftover.Count -eq 0) ($leftover -join ', ')
if (-not $KeepExistingSinhala) {
    $stockSubstitute = $null
    if ($null -ne $substitutes) { $stockSubstitute = $substitutes.GetValue($stockLayoutId) }
    Check 'the stale stock-layout substitution is removed' ($null -eq $stockSubstitute) ([string]$stockSubstitute)

    $preload = Get-Item 'HKCU:\Keyboard Layout\Preload' -ErrorAction SilentlyContinue
    $stockPreload = $false
    if ($null -ne $preload) {
        foreach ($name in @($preload.GetValueNames())) {
            if ([string]$preload.GetValue($name) -ieq $stockLayoutId) { $stockPreload = $true }
        }
    }
    Check 'the selected cleanup option removes the stock Sinhala preload' (-not $stockPreload) '0000045b remains in Keyboard Layout\Preload'
}

Check 'the previous custom layout registration is gone' ($null -eq (Get-Item $legacyLayoutKey -ErrorAction SilentlyContinue)) $legacyLayoutKey
Check 'the obsolete prototype layout registration is gone' ($null -eq (Get-Item $prototypeLayoutKey -ErrorAction SilentlyContinue)) $prototypeLayoutKey

$retired = Get-Item 'HKLM:\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\b000045b' -ErrorAction SilentlyContinue
Check 'no retired private layout entry' ($null -eq $retired) 'HKLM ...\Keyboard Layouts\b000045b is still there'

$serviceKey = 'HKLM:\SOFTWARE\Classes\CLSID\' + $clsid + '\InprocServer32'
$service = Get-Item $serviceKey -ErrorAction SilentlyContinue
$registeredDll = $null
if ($null -ne $service) { $registeredDll = $service.GetValue('') }
Check 'the branded TSF profile is registered' ($null -ne $service -and $null -ne $tipDll -and $registeredDll -eq $tipDll.FullName) ([string]$registeredDll)
$profileKey = 'HKLM:\SOFTWARE\Microsoft\CTF\TIP\' + $clsid + '\LanguageProfile\0x0000045B\' + $profileGuid
$profileRegistration = Get-ItemProperty $profileKey -ErrorAction SilentlyContinue
Check 'the registered TSF profile has its branded icon' ($null -ne $profileRegistration -and $profileRegistration.IconFile -eq $expectedIcon) $profileKey

# ------------------------------------------------------------ 3. tray host
Start-Sleep -Seconds 3
$hook = Get-Process -Name liyanasekara-hook -ErrorAction SilentlyContinue
Check 'the tray host is running' ($null -ne $hook) ('liyanasekara-hook.exe is not running; hook.log: ' + ((Tail $hookLog 5) -join ' | '))
$hookText = ''
if (Test-Path $hookLog) {
    $hookText = Get-Content $hookLog -Raw -Encoding UTF8
}
Check 'the keyboard hook is installed' ($hookText -match 'hook ready') ((Tail $hookLog 5) -join ' | ')

# ------------------------------------------------- 3b. what the switcher draws
# TSF enumerates the branded text service separately from the user's language
# list. Verify its registered identity independently; the per-user list checks
# above determine which Sinhala input methods the installer leaves enabled.
if ($Registrar) {
    Step 'TSF profile catalog:'
    $profiles = @()
    if (Test-Path $Registrar) {
        $profiles = @(& $Registrar 'profiles' 2>&1 | ForEach-Object { $_.ToString().Trim() } |
            Where-Object { $_.Length -gt 0 })
    }
    foreach ($line in $profiles) {
        Step ('  ' + $line)
    }
    $siProfiles = @($profiles | Where-Object { $_ -match 'langid=0x045b' })
    $branded = @($siProfiles | Where-Object {
        $_ -match 'type=1' -and $_ -match 'LiyanaSekara'
    })
    Check 'the TSF profile catalog includes the branded profile once' ($branded.Count -eq 1) ($siProfiles -join ' | ')
} else {
    Step 'switcher: no -Registrar given, skipped'
}

# ------------------------------------------------------- 4. settings window
Step 'starting the settings window'
$settingsExe = Join-Path $app 'liyanasekara-settings.exe'
$settings = $null
if (Test-Path $settingsExe) {
    $settings = Start-Process -FilePath $settingsExe -PassThru
    Start-Sleep -Seconds 8
    $settings.Refresh()
}
$settingsText = ''
if (Test-Path $settingsLog) {
    $settingsText = Get-Content $settingsLog -Raw -Encoding UTF8
    foreach ($line in ($settingsText.Trim() -split "`r?`n")) {
        Step ('  settings.log: ' + $line)
    }
}
$alive = $null -ne $settings -and -not $settings.HasExited
Check 'the settings window reports it started' ($settingsText -match 'start version=') ('settings.log: ' + ((Tail $settingsLog 5) -join ' | '))
Check 'the settings window stays up' $alive ('the process exited with code ' + $(if ($null -eq $settings) { 'not started' } elseif ($settings.HasExited) { $settings.ExitCode } else { 'running' }))
Check 'the settings window reported no failure' (-not ($settingsText -match 'failed|panic')) ((Tail $settingsLog 5) -join ' | ')
if ($alive) {
    Stop-Process -Id $settings.Id -Force -ErrorAction SilentlyContinue
}

# ------------------------------------------- 4b. the app's own icon
# Starting the executable again while the host is running is what the app's
# Start-menu icon and every "open the app" reflex do, and it has to open the
# settings window. It used to return without a word - the launch path had a
# broken path separator and never reached CreateProcess - which reads to a user
# as the program doing nothing at all.
Step 'starting the app again, the way its icon does'
$startsBefore = 0
if (Test-Path $settingsLog) {
    $startsBefore = @(Select-String -Path $settingsLog -Pattern 'start version=').Count
}
Start-Process -FilePath (Join-Path $app 'liyanasekara-hook.exe') | Out-Null
$opened = $null
for ($tries = 0; $tries -lt 20 -and $null -eq $opened; $tries++) {
    Start-Sleep -Seconds 1
    $opened = Get-Process -Name liyanasekara-settings -ErrorAction SilentlyContinue | Select-Object -First 1
}
$startsAfter = 0
if (Test-Path $settingsLog) {
    $startsAfter = @(Select-String -Path $settingsLog -Pattern 'start version=').Count
}
Check 'a second start opens the settings window' ($null -ne $opened) ('no settings process appeared; hook.log: ' + ((Tail $hookLog 4) -join ' | '))
Check 'the settings window logged that start' ($startsAfter -gt $startsBefore) ('start lines: ' + $startsBefore + ' -> ' + $startsAfter)
if ($null -ne $opened) {
    Stop-Process -Id $opened.Id -Force -ErrorAction SilentlyContinue
}

# ------------------------------------------- 5. typing through the real path
# The hook ignores injected keys unless it is told to expect them, and the
# installer starts it without that allowance - so the host is restarted with
# the flag, which is how the automated typing tests have always driven it.
if ($TypingExe) {
    Step 'typing through the installed hook'
    if (-not (Test-Path $TypingExe)) {
        Check 'the typing test exists' $false ('no ' + $TypingExe)
    } else {
        Stop-Process -Name liyanasekara-hook -Force -ErrorAction SilentlyContinue
        Start-Sleep -Seconds 2
        $env:LIYANASEKARA_ALLOW_INJECTED = '1'
        Start-Process -FilePath (Join-Path $app 'liyanasekara-hook.exe') | Out-Null
        Start-Sleep -Seconds 3
        $typingPath = (Resolve-Path $TypingExe).Path
        $typingArgs = @('--layout', $stockLayoutId)
        if ($TypingCorpus -and (Test-Path $TypingCorpus)) {
            $corpusPath = (Resolve-Path $TypingCorpus).Path
            $corpusLines = @(Get-Content $corpusPath -Encoding UTF8 | Where-Object { $_.Trim().Length -gt 0 })
            Step ('  corpus: ' + $corpusLines.Count + ' phrase(s), ' + (($corpusLines | ForEach-Object { $_.Length } | Measure-Object -Sum).Sum) + ' characters, typed with fast human-like pacing')
            $typingArgs += @('--human', $corpusPath)
        } elseif ($TypingCorpus) {
            Step ('  corpus missing: ' + $TypingCorpus)
        }
        $typing = Start-Process -FilePath $typingPath -ArgumentList $typingArgs -NoNewWindow -Wait -PassThru
        Check 'the typing test passes' ($typing.ExitCode -eq 0) ('typing_e2e.exe exited ' + $typing.ExitCode)
    }
} else {
    Step 'typing: no -TypingExe given, skipped'
}

# ------------------------------------------------------------- 6. uninstall
if (-not $SkipUninstall) {
    Step 'uninstalling'
    $uninstaller = Join-Path $app 'unins000.exe'
    if (Test-Path $uninstaller) {
        # Inno's uninstaller copies itself and returns at once, so the wait is
        # on the files disappearing rather than on a process exit.
        Start-Process -FilePath $uninstaller `
            -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' | Out-Null
        $waited = 0
        while ((Test-Path (Join-Path $app 'liyanasekara-hook.exe')) -and $waited -lt 120) {
            Start-Sleep -Seconds 2
            $waited += 2
        }
        Check 'the installed files are gone' (-not (Test-Path (Join-Path $app 'liyanasekara-hook.exe'))) ('still there after ' + $waited + 's: ' + $app)
        Check 'the host was stopped' ($null -eq (Get-Process -Name liyanasekara-hook -ErrorAction SilentlyContinue)) 'liyanasekara-hook.exe is still running'

        $substitutes = Get-Item 'HKCU:\Keyboard Layout\Substitutes' -ErrorAction SilentlyContinue
        $leftover = @()
        if ($null -ne $substitutes) {
            $leftover = @($substitutes.Property | Where-Object {
                $_ -match ('^(?i)(b000045b|' + $legacyLayoutId + '|' + $prototypeLayoutId + ')$')
            })
        }
        Check 'no retired product substitute entry is left' ($leftover.Count -eq 0) ($leftover -join ', ')

        $legacyLayout = Get-Item $legacyLayoutKey -ErrorAction SilentlyContinue
        Check 'the old custom layout registration is removed' ($null -eq $legacyLayout) $legacyLayoutKey
        $prototypeLayout = Get-Item $prototypeLayoutKey -ErrorAction SilentlyContinue
        Check 'the obsolete prototype registration is removed' ($null -eq $prototypeLayout) $prototypeLayoutKey
        Check 'the TSF profile registration is removed' (-not (Test-Path ('HKLM:\SOFTWARE\Classes\CLSID\' + $clsid))) $serviceKey

        # Keep Windows' Sinhala language and stock layout available after removing
        # the product-owned profile.
        $si = @(SinhalaEntries)
        $remainingTips = @()
        if ($si.Count -gt 0) { $remainingTips = @($si[0].InputMethodTips) }
        Check 'the branded profile is removed from the Sinhala list' ($si.Count -eq 1 -and $remainingTips -notcontains $brandedTip) ($remainingTips -join ', ')
        Check 'the Windows Sinhala keyboard remains available' ($remainingTips -contains ('045B:' + $stockLayoutId)) ($remainingTips -join ', ')
        $preload = Get-Item 'HKCU:\Keyboard Layout\Preload' -ErrorAction SilentlyContinue
        $stockPreload = $false
        if ($null -ne $preload) {
            foreach ($name in @($preload.GetValueNames())) {
                if ([string]$preload.GetValue($name) -ieq $stockLayoutId) { $stockPreload = $true }
            }
        }
        Check 'the Windows Sinhala preload is restored on uninstall' $stockPreload '0000045b is missing from Keyboard Layout\Preload'
        foreach ($layoutId in $systemLayoutIds) {
            $path = Join-Path $systemLayoutRoot $layoutId
            Check ("system-wide layout restored to original state: " + $layoutId) ((Get-SystemLayoutSnapshot $layoutId) -ceq $systemLayoutState[$layoutId]) $path
        }
    } else {
        Check 'the uninstaller is installed' $false ('no unins000.exe in ' + $app)
    }
}

# -------------------------------------------------------------- wrap it up
if ($script:Pass) {
    Line 'RESULT: PASS'
    exit 0
}
Line 'RESULT: FAIL'
exit 1
