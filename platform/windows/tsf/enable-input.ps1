# Makes LiyanaSekara show up in Windows' own language list, by name and by icon.
#
# Two things have to be true before Windows offers "LiyanaSekara" under Sinhala:
#
#   The text service must be registered machine-wide (HKLM), which needs an
#   elevation prompt. This script asks for it instead of insisting that the
#   whole script run elevated.
#
#   The Sinhala language entry in the user's profile must list the service's
#   profile id. The language list is written through its own PowerShell API
#   (Get-WinUserLanguageList / Set-WinUserLanguageList) rather than by hand:
#   the hand-written registry shape leaves the plain Sinhala layout enabled in
#   TSF's own bookkeeping (SortOrder\AssemblyItem, Assemblies), which puts a
#   second, nameless "Sinhala keyboard" stop in Win+Space that no registry edit
#   removes. One pass through the API rewrites all of those stores consistently
#   and leaves exactly one keyboard under Sinhala, the service itself.
#
# The plain Sinhala layout is deliberately NEVER put in the list, not even for a
# moment. The earlier revision added it in one pass and removed it in the next,
# betting that ctfmon would rebuild every derived store in between; when ctfmon
# was down (an update kills it) the removal did not fully propagate, and the
# plain layout resurfaced under Settings > Sinhala > Keyboards - which is the
# "extra Sinhala keyboard" that kept coming back after every update. Writing the
# final list directly is enough: the write only matters when the list content
# actually changes, which is exactly when the rebuild is needed.
#
# The keyboard underneath the language stays the US layout, substituted through
# HKCU\Keyboard Layout\Substitutes (0000045b = 00000409). The input path runs in
# the keyboard hook, not in the text service, and the hook needs the thread's
# keyboard layout to answer langid 0x045B while every physical key still means
# what it means in English, which is what the substitute keeps true.
#
# Windows reads the list when the language bar starts, so a sign-out (or a
# restart of ctfmon) may be needed before the change is visible.

[CmdletBinding()]
param(
    [string] $TipDll,
    [switch] $NoRegister,
    [switch] $Remove,
    [switch] $Normalize
)

$ErrorActionPreference = 'Stop'

if (-not $TipDll) {
    $TipDll = Join-Path $PSScriptRoot 'build\tip_x64.dll'
}

$clsid = '{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}'
$profile = '{6E1B9A40-2C77-4B0E-8F51-9A3C5D2E7B10}'
$langTag = 'si'
$langId = '045B'
$layoutId = '0000045b'
$tipId = $langId + ':' + $clsid + $profile
$plainLayout = $langId + ':' + $layoutId

$profileRoot = 'HKCU:\Control Panel\International\User Profile'
$layoutRoot = 'HKCU:\Keyboard Layout'
$ctfRoot = 'HKCU:\Software\Microsoft\CTF'

function Write-Backup {
    $dir = Join-Path $env:LOCALAPPDATA 'LiyanaSekara'
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $tagged = Join-Path $dir "input-backup-$stamp.reg"
    & reg.exe export 'HKCU\Control Panel\International\User Profile' $tagged /y | Out-Null
    & reg.exe export 'HKCU\Keyboard Layout' ($tagged -replace '\.reg$', '-layout.reg') | Out-Null
    & reg.exe export 'HKCU\Software\Microsoft\CTF' ($tagged -replace '\.reg$', '-ctf.reg') | Out-Null
    return $tagged
}

function Restore-Backup([string] $path) {
    & reg.exe import $path | Out-Null
    & reg.exe import ($path -replace '\.reg$', '-layout.reg') | Out-Null
    & reg.exe import ($path -replace '\.reg$', '-ctf.reg') | Out-Null
}

function Register-Tip([string] $dll) {
    if (-not (Test-Path $dll)) { throw "text service not found: $dll" }
    $regsvr = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
    $process = Start-Process -FilePath $regsvr -ArgumentList '/s', "`"$dll`"" -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "regsvr32 failed with $($process.ExitCode)" }
}

# The language list as it is persisted, read straight from the profile store.
# The PowerShell API is not used here on purpose: in the first moments of a
# sign-in it can report the input methods as still empty while the store
# already holds them, and that transient lie used to send this script's heal
# path running at every boot - the very race that kept resurrecting the plain
# layout. The registry does not have a settling period.
function Get-LanguageTips {
    $si = Join-Path $profileRoot $langTag
    if (-not (Test-Path $si)) { return @() }
    $key = Get-Item $si
    return @($key.Property | Where-Object { $_ -like '*:*' })
}

# Rewrites the language list so the Sinhala language carries exactly the given
# input methods, and lets Windows maintain every store derived from it: the
# per-user profile key, Preload, Substitutes' dummy layouts, TSF's SortOrder and
# Assemblies bookkeeping. A plain Set-ItemProperty on the profile key does not
# reach those, and the stale ones are what showed the second keyboard.
function Set-LanguageTips([string[]] $tips) {
    $list = Get-WinUserLanguageList
    if (-not ($list.LanguageTag -contains $langTag)) {
        $list.Add($langTag)
    }
    $entry = $list | Where-Object { $_.LanguageTag -eq $langTag }
    $entry.InputMethodTips.Clear()
    foreach ($tip in $tips) {
        [void]$entry.InputMethodTips.Add($tip)
    }
    Set-WinUserLanguageList $list -Force
}

# One layout id, substituted to the US layout. Windows then answers 0x045B for
# the language while every physical key still means what it means in English,
# which is what the hook expects: it decides the character itself.
function Set-LayoutEntry {
    $substitutesPath = Join-Path $layoutRoot 'Substitutes'
    if (-not (Test-Path $substitutesPath)) { New-Item -Path $substitutesPath | Out-Null }
    Set-ItemProperty -Path $substitutesPath -Name $layoutId -Value '00000409'
}

# TSF's per-user keyboard bookkeeping for the Sinhala language. An assembly
# item that points at the raw Sinhala layout (0x045B045B, not the substituted
# 0x0409045B) is the plain keyboard riding along; our item carries the CLSID
# and KeyboardLayout 0. These strays are what the Settings page can keep
# showing after a re-registration race, and they sit in HKCU, where no
# elevation is needed to remove them.
function Get-StrayAssemblyItems {
    $order = Join-Path $ctfRoot ("SortOrder\AssemblyItem\0x" + $langId)
    if (-not (Test-Path $order)) { return @() }
    return @(Get-ChildItem $order -Recurse -ErrorAction SilentlyContinue |
        Where-Object {
            ($_.PSChildName -match '^\d{8}$') -and
            ($_.GetValue('KeyboardLayout') -eq 0x045B045B)
        })
}

function Repair-TsfStores {
    foreach ($stray in (Get-StrayAssemblyItems)) {
        Remove-Item -Path $stray.PSPath -Recurse -Force
        Write-Output "removed stray Sinhala keyboard bookkeeping: $($stray.PSPath)"
    }
}

# The whole picture this script wants, in the stores that outlive it.
function Test-LanguageList {
    $tips = @(Get-LanguageTips)
    if ($tips.Count -ne 1 -or $tips[0] -ne $tipId) { return $false }
    $substitutes = Get-ItemProperty -Path (Join-Path $layoutRoot 'Substitutes') -Name $layoutId -ErrorAction SilentlyContinue
    if ($null -eq $substitutes) { return $false }
    return (@(Get-StrayAssemblyItems).Count -eq 0)
}

# Normalize is the hook's startup call: everything is checked, and only when
# something really has crept in - a re-registration race, an install that ran
# while ctfmon was down, the Windows fallback that adds the plain layout when
# the text service looks missing - is the fix path run. A clean machine costs
# one PowerShell process and touches nothing.
if ($Normalize) {
    if (Test-LanguageList) {
        exit 0
    }
}

if ($Remove) {
    # The installer unregisters the DLL itself; what is left here is the user's
    # language list, which must not keep offering a keyboard that no longer
    # exists. The plain layout here is wanted: it is what the language falls
    # back to once LiyanaSekara is gone.
    $backup = Write-Backup
    Set-LanguageTips @($plainLayout)
    Write-Output 'the language list no longer offers LiyanaSekara'
    exit 0
}

if (-not $NoRegister -and -not $Normalize) {
    Register-Tip $TipDll
    Write-Output "registered $TipDll"
}

$backup = Write-Backup
Write-Output "backup $backup"

Set-LayoutEntry
# One pass, straight to the final list. The write is only a real change when
# something is in fact wrong, and a real change is what makes Windows rebuild
# the derived stores. The plain layout never enters the list, so no rebuild
# can ever bring it back.
Set-LanguageTips @($tipId)
# The list write regenerates the preload bookkeeping around it, and on some
# builds that takes the substitute entry with it; write it again so the
# thread layout keeps answering 0x045B with US keys.
Set-LayoutEntry
Repair-TsfStores

# The list write settles asynchronously: the profile store can read back
# empty in the moments right after Set-WinUserLanguageList, which is not a
# failure - it is the update still landing. Give it a few seconds before
# judging; a genuinely failed heal does not recover on its own.
$settled = $false
for ($wait = 0; $wait -lt 20; $wait++) {
    if (Test-LanguageList) { $settled = $true; break }
    Start-Sleep -Milliseconds 500
}
if ($settled) {
    Write-Output 'language list now offers:'
    $final = Get-WinUserLanguageList
    $final | Where-Object { $_.LanguageTag -eq $langTag } |
        ForEach-Object { $_.InputMethodTips } |
        ForEach-Object { Write-Output "  $_" }
    Write-Output 'sign out or restart ctfmon to see it in Settings and on the language bar'
} else {
    Restore-Backup $backup
    Write-Output 'restored the backup; nothing was changed'
}
