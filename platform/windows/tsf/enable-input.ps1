# Makes LiyanaSekara show up in Windows' own language list, by name and by icon.
#
# Two things have to be true before Windows offers "LiyanaSekara" under Sinhala:
#
#   The text service must be registered machine-wide (HKLM), which needs an
#   elevation prompt. This script asks for it instead of insisting that the whole
#   script run elevated.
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

function Test-Result([string] $backup) {
    $list = Get-WinUserLanguageList
    $entry = $list | Where-Object { $_.LanguageTag -eq $langTag }
    if ($null -eq $entry) {
        Write-Warning 'the Sinhala language fell out of the language list'
        return $false
    }
    $tips = @($entry.InputMethodTips)
    if ($tips.Count -ne 1 -or $tips[0] -ne $tipId) {
        Write-Warning 'the language list did not keep exactly one LiyanaSekara entry'
        return $false
    }
    $substitutes = Get-ItemProperty -Path (Join-Path $layoutRoot 'Substitutes') -Name $layoutId -ErrorAction SilentlyContinue
    if ($null -eq $substitutes) {
        Write-Warning 'the layout substitute entry is missing'
        return $false
    }
    return $true
}

# Normalize is the hook's startup call: the list is checked, and only when
# something else has crept in under Sinhala - a re-registration race, an
# install that ran while ctfmon was down - is the fix path run. A clean list
# costs one PowerShell process and touches nothing.
if ($Normalize) {
    $list = Get-WinUserLanguageList
    $entry = $list | Where-Object { $_.LanguageTag -eq $langTag }
    $tips = @($entry.InputMethodTips)
    $substitutes = Get-ItemProperty -Path (Join-Path $layoutRoot 'Substitutes') -Name $layoutId -ErrorAction SilentlyContinue
    if ($null -ne $entry -and $tips.Count -eq 1 -and $tips[0] -eq $tipId -and $null -ne $substitutes) {
        exit 0
    }
}

if ($Remove) {
    # The installer unregisters the DLL itself; what is left here is the user's
    # language list, which must not keep offering a keyboard that no longer exists.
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
# Two passes. Writing the same list the language already carries is optimized
# away, and stale TSF state survives it - a re-registration can leave the plain
# Sinhala layout enabled again. One pass with the plain layout present forces
# Windows to rebuild every derived store around it; the second pass removes it,
# and the rebuild leaves exactly one keyboard behind.
Set-LanguageTips @($tipId, $plainLayout)
Set-LanguageTips @($tipId)

if (Test-Result $backup) {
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
