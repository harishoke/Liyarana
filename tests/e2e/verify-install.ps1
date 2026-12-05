# Installs LiyanaSekara's setup silently and checks what the machine is left
# with, in the order a user meets it: the files, the language list, the tray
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
# Nothing here asks a question or waits for a click: the installer runs with
# /SILENT (the same quiet path the tray host's updater takes), the settings
# window is started and closed from the script, and the typing test drives a
# window of its own with SendInput. On a runner the whole run is invisible; in
# the sandbox it happens in the sandbox's own session.
#
#   .\verify-install.ps1 -Installer C:\dist\LiyanaSekara-0.5.3-setup.exe `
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
    # what the language switcher draws - the TSF profile enumeration, which is
    # not the same thing as the language list - and fails on a second Sinhala
    # keyboard there.
    [string] $Registrar = '',

    # Leave the install in place instead of uninstalling at the end. The
    # sandbox keeps it off so its session cannot hold a file the uninstaller
    # needs to remove mid-run; nobody want that on a runner either.
    [switch] $SkipUninstall,

    # A second copy of the report, appended, for the sandbox's share folder.
    [string] $ResultsFile = ''
)

$ErrorActionPreference = 'Continue'
$script:Pass = $true
$app = Join-Path $env:ProgramFiles 'LiyanaSekara'
$clsid = '{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}'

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
# after the keyboards the language carries ("045B:0000045B" beside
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
    try {
        $list = @(Get-WinUserLanguageList)
        $script:LanguageListSource = 'language list'
        return @($list | Where-Object { $_.LanguageTag -eq 'si' })
    } catch {
        $script:LanguageListSource = 'language list (registry)'
        return @(SinhalaFromRegistry)
    }
}

if (-not (Test-Path $Installer)) {
    Line ('FAIL: no installer at ' + $Installer)
    Line 'RESULT: FAIL'
    exit 1
}
$installerPath = (Resolve-Path $Installer).Path

# The log is append-only across runs; it starts empty here so "hook ready" can
# only be this run's line.
$liyanaLocal = Join-Path $env:LOCALAPPDATA 'LiyanaSekara'
$hookLog = Join-Path $liyanaLocal 'hook.log'
$settingsLog = Join-Path $liyanaLocal 'settings.log'
Remove-Item $hookLog, $settingsLog -ErrorAction SilentlyContinue

# ---------------------------------------------------------------- 1. install
Step ('installing ' + (Split-Path -Leaf $installerPath) + ' silently')
$install = Start-Process -FilePath $installerPath `
    -ArgumentList '/SILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru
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

foreach ($name in @('liyanasekara-hook.exe', 'liyanasekara-settings.exe',
                    'liyanasekara.ico', 'enable-input.ps1', 'unins000.exe')) {
    Check ('installed: ' + $name) (Test-Path (Join-Path $app $name)) ('missing from ' + $app)
}
Check 'no text service dll installed' (-not (Test-Path (Join-Path $app 'tip_x64.dll'))) 'tip_x64.dll is in the install folder'

# ------------------------------------------------------- 2. language identity
$si = @(SinhalaEntries)
Step ('from the ' + $script:LanguageListSource + ':')
Check 'the Sinhala language exists once' ($si.Count -eq 1) ('si entries: ' + $si.Count)
if ($si.Count -ge 1) {
    $tips = @($si[0].InputMethodTips)
    foreach ($tip in $tips) {
        Step ('  tip: ' + $tip)
    }
    Check 'Sinhala carries exactly one keyboard' ($tips.Count -eq 1) ($tips -join ', ')
    Check 'that keyboard is the stock layout' ($tips.Count -ge 1 -and $tips[0] -ieq '045B:0000045B') ($tips -join ', ')
}

$substitutes = Get-Item 'HKCU:\Keyboard Layout\Substitutes' -ErrorAction SilentlyContinue
$leftover = @()
if ($null -ne $substitutes) {
    $leftover = @($substitutes.Property | Where-Object { $_ -match '^(?i)(0000045b|b000045b)$' })
}
Check 'no substitute entries for the Sinhala layout' ($leftover.Count -eq 0) ($leftover -join ', ')

$retired = Get-Item 'HKLM:\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\b000045b' -ErrorAction SilentlyContinue
Check 'no retired private layout entry' ($null -eq $retired) 'HKLM ...\Keyboard Layouts\b000045b is still there'

$registered = @(@(
    ('HKLM:\SOFTWARE\Classes\CLSID\' + $clsid),
    ('HKLM:\SOFTWARE\Classes\WOW6432Node\CLSID\' + $clsid)
) | Where-Object { Test-Path $_ })
Check 'no text service registration left' ($registered.Count -eq 0) ($registered -join ', ')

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
# Win+Space draws the TSF input-processor profiles, and a second one under the
# Sinhala language - "Sinhala, US keyboard" beside "Sinhala, Sinhala keyboard" -
# is the duplicate the language list cannot show: it is not in the list, so the
# list checks above pass while the user sees two keyboards.
if ($Registrar) {
    Step 'what the switcher draws:'
    $profiles = @()
    if (Test-Path $Registrar) {
        $profiles = @(& $Registrar 'profiles' 2>&1 | ForEach-Object { $_.ToString().Trim() } |
            Where-Object { $_.Length -gt 0 })
    }
    foreach ($line in $profiles) {
        Step ('  ' + $line)
    }
    $siProfiles = @($profiles | Where-Object { $_ -match 'type=2 langid=0x045b hkl=' })
    Check 'the Sinhala language carries one keyboard' ($siProfiles.Count -eq 1) ('keyboards: ' + ($siProfiles -join ' | '))
    $stock = @($siProfiles | Where-Object { $_ -match 'hkl=0x045b045b' })
    Check 'that keyboard is the stock Sinhala layout' ($stock.Count -eq 1) ($siProfiles -join ' | ')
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
        $typingArgs = @()
        if ($TypingCorpus -and (Test-Path $TypingCorpus)) {
            $corpusPath = (Resolve-Path $TypingCorpus).Path
            $corpusLines = @(Get-Content $corpusPath -Encoding UTF8 | Where-Object { $_.Trim().Length -gt 0 })
            Step ('  corpus: ' + $corpusLines.Count + ' phrase(s), ' + (($corpusLines | ForEach-Object { $_.Length } | Measure-Object -Sum).Sum) + ' characters, typed with fast human-like pacing')
            $typingArgs = @('--human', $corpusPath)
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
            $leftover = @($substitutes.Property | Where-Object { $_ -match '^(?i)(0000045b|b000045b)$' })
        }
        Check 'no substitute entry is left' ($leftover.Count -eq 0) ($leftover -join ', ')

        # The install put the Sinhala language in the list, so the uninstall takes
        # it back out: nothing of this product may be left behind for the user to
        # find in Settings. The stock layout is Windows' own and stays on the
        # machine - only the list entry goes.
        $si = @(SinhalaEntries)
        Check 'the Sinhala language entry is gone' ($si.Count -eq 0) ('si still listed: ' + (($si | ForEach-Object { $_.InputMethodTips }) -join ', '))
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
