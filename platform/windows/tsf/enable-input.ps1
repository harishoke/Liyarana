# Makes Liyarana show up in Windows' own language list, by name and by icon.
#
# Two things have to be true before Windows offers "Liyarana" under Sinhala:
#
#   The text service must be registered machine-wide (HKLM), which needs an
#   elevation prompt. This script asks for it instead of insisting that the whole
#   script run elevated.
#
#   The Sinhala language entry in the user's profile must list the service's
#   profile id. Windows builds that list from
#   HKCU\Control Panel\International\User Profile\<tag>, one value per input
#   method, so the entry is written there and verified straight afterwards.
#
# The plain keyboard-layout entry is removed at the same time, both from the
# language list and from the preload list, leaving one keyboard under Sinhala.
# Two entries would put an extra stop between Sinhala and English on Win+Space,
# and the layout entry is the one with no name to show.
#
# The input path still runs in the keyboard hook, not in the text service, so
# nothing here changes how typing behaves. The hook only asks which language the
# keyboard is in, and it needs that answer to stay 0x045B. The Substitutes entry
# alone keeps that answer: when the Si language is active, Windows resolves its
# default layout id 0000045b through Substitutes to the US layout, so the thread
# HKL keeps langid 0x045B while every physical key still means what it means in
# English, which is what the hook expects: it decides the character itself.
#
# Windows reads the list when the language bar starts, so a sign-out (or a
# restart of ctfmon) may be needed before the change is visible.

[CmdletBinding()]
param(
    [string] $TipDll,
    [switch] $NoRegister,
    [switch] $Remove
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

$profileRoot = 'HKCU:\Control Panel\International\User Profile'
$profileKey = Join-Path $profileRoot $langTag
$layoutRoot = 'HKCU:\Keyboard Layout'

function Write-Backup {
    $dir = Join-Path $env:LOCALAPPDATA 'Liyarana'
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $tagged = Join-Path $dir "input-backup-$stamp.reg"
    & reg.exe export 'HKCU\Control Panel\International\User Profile' $tagged /y | Out-Null
    & reg.exe export 'HKCU\Keyboard Layout' ($tagged -replace '\.reg$', '-layout.reg') /y | Out-Null
    return $tagged
}

function Restore-Backup([string] $path) {
    & reg.exe import $path | Out-Null
    & reg.exe import ($path -replace '\.reg$', '-layout.reg') | Out-Null
}

function Get-Languages {
    # A profile that never had a second language may not carry the value at all.
    $value = Get-ItemProperty -Path $profileRoot -Name Languages -ErrorAction SilentlyContinue
    if ($null -eq $value) { return @() }
    return $value.Languages
}

function Register-Tip([string] $dll) {
    if (-not (Test-Path $dll)) { throw "text service not found: $dll" }
    $regsvr = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
    $process = Start-Process -FilePath $regsvr -ArgumentList '/s', "`"$dll`"" -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "regsvr32 failed with $($process.ExitCode)" }
}

function Add-PreloadEntry([string] $id) {
    # Preload lists keyboard layout ids by number. The key is never recreated: the
    # registry provider empties a key it is told to create again, and every layout
    # that was in it then disappears from the language bar.
    $preloadPath = Join-Path $layoutRoot 'Preload'
    if (-not (Test-Path $preloadPath)) {
        throw 'no keyboard layout list; set up a keyboard before running this'
    }
    $entries = (Get-ItemProperty -Path $preloadPath).PSObject.Properties |
        Where-Object { $_.Name -match '^\d+$' }
    if ($entries | Where-Object { $_.Value -eq $id }) { return }
    $next = 1
    if ($entries) {
        $next = ([int](($entries | ForEach-Object { [int]$_.Name } | Measure-Object -Maximum).Maximum)) + 1
    }
    Set-ItemProperty -Path $preloadPath -Name ([string]$next) -Value $id
}

function Remove-PreloadEntry([string] $id) {
    # A layout sitting in the preload list but owned by no language shows up in
    # Win+Space as its own keyboard, which is the second Sinhala entry this
    # script is here to prevent. The Substitutes entry stays, so the hook still
    # sees langid 0x045B.
    $preloadPath = Join-Path $layoutRoot 'Preload'
    if (-not (Test-Path $preloadPath)) { return }
    $entries = (Get-ItemProperty -Path $preloadPath).PSObject.Properties |
        Where-Object { $_.Name -match '^\d+$' -and $_.Value -eq $id }
    foreach ($entry in $entries) {
        Remove-ItemProperty -Path $preloadPath -Name $entry.Name
    }
}

function Set-LayoutEntry {
    # One layout id, substituted to the US layout. Windows then answers 0x045B for
    # the language while every physical key still means what it means in English,
    # which is what the hook expects: it decides the character itself.
    Add-PreloadEntry '00000409'
    Remove-PreloadEntry $layoutId

    $substitutesPath = Join-Path $layoutRoot 'Substitutes'
    if (-not (Test-Path $substitutesPath)) { New-Item -Path $substitutesPath | Out-Null }
    Set-ItemProperty -Path $substitutesPath -Name $layoutId -Value '00000409'
}

function Test-Result([string] $tip, [string] $backup) {
    $languages = Get-Languages
    if (-not ($languages -contains $langTag)) {
        Write-Warning 'the Sinhala language fell out of the language list'
        Restore-Backup $backup
        return $false
    }
    $values = (Get-Item -Path $profileKey).GetValueNames()
    if (-not ($values -contains $tip)) {
        Write-Warning 'the profile entry did not stick'
        Restore-Backup $backup
        return $false
    }
    $substitutes = Get-ItemProperty -Path (Join-Path $layoutRoot 'Substitutes') -Name $layoutId -ErrorAction SilentlyContinue
    if ($null -eq $substitutes) {
        Write-Warning 'the layout entry is missing'
        Restore-Backup $backup
        return $false
    }
    $preload = (Get-ItemProperty -Path (Join-Path $layoutRoot 'Preload')).PSObject.Properties |
        Where-Object { $_.Name -match '^\d+$' } | ForEach-Object { $_.Value }
    if (-not ($preload -contains '00000409')) {
        Write-Warning 'the keyboard layout list lost an entry'
        Restore-Backup $backup
        return $false
    }
    if ($preload -contains $layoutId) {
        Write-Warning 'the plain Sinhala layout still has a preload entry'
        Restore-Backup $backup
        return $false
    }
    return $true
}

function Add-LanguageEntry {
    # A machine that never had Sinhala listed has no entry to write into. One is
    # created in the shape Windows writes it: the display-name resource and the
    # features the language wants, nothing else.
    if (Test-Path $profileKey) { return }
    New-Item -Path $profileKey | Out-Null
    Set-ItemProperty -Path $profileKey -Name 'CachedLanguageName' -Value '@Winlangdb.dll,-1550' -Type String
    Set-ItemProperty -Path $profileKey -Name 'FeaturesToInstall' -Value 0xe3 -Type DWord
}

if ($Remove) {
    # The installer unregisters the DLL itself; what is left here is the user's
    # language list, which must not keep offering a keyboard that no longer exists.
    $backup = Write-Backup
    if (Test-Path $profileKey) {
        Remove-ItemProperty -Path $profileKey -Name $tipId -ErrorAction SilentlyContinue
        Set-ItemProperty -Path $profileKey -Name ($langId + ':' + $layoutId) -Value 1 -Type DWord
    }
    # Stock Sinhala again: the plain layout takes over, so it needs its preload
    # entry back.
    Add-PreloadEntry $layoutId
    Write-Output 'the language list no longer offers Liyarana'
    exit 0
}

if (-not $NoRegister) {
    Register-Tip $TipDll
    Write-Output "registered $TipDll"
}

$backup = Write-Backup
Write-Output "backup $backup"

Add-LanguageEntry

# One keyboard per language: our service, not the nameless layout entry.
Remove-ItemProperty -Path $profileKey -Name ($langId + ':' + $layoutId) -ErrorAction SilentlyContinue
Set-ItemProperty -Path $profileKey -Name $tipId -Value 1 -Type DWord

$languages = Get-Languages
if (-not ($languages -contains $langTag)) {
    Set-ItemProperty -Path $profileRoot -Name Languages -Value (@($languages) + $langTag) -Type MultiString
}

Set-LayoutEntry

if (Test-Result $tipId $backup) {
    Write-Output 'language list now offers:'
    (Get-Item -Path $profileKey).GetValueNames() |
        Where-Object { $_ -match '^[0-9A-Fa-f]{4}:' } |
        ForEach-Object { Write-Output "  $_" }
    Write-Output 'sign out or restart ctfmon to see it in Settings and on the language bar'
}
