# Keeps Windows' Sinhala input profile aligned with the installed LiyanaSekara TSF.

[CmdletBinding()]
param(
    [string] $TipDll,
    [string] $ProfileTool,
    [switch] $NoRegister,
    [switch] $Remove,
    [switch] $Normalize,
    [switch] $CleanSinhala,
    [switch] $KeepExistingSinhala
)

$ErrorActionPreference = 'Stop'

$langTag = 'si'
$langId = '045B'
$clsid = '{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}'
$profile = '{6E1B9A40-2C77-4B0E-8F51-9A3C5D2E7B10}'
$tipId = $langId + ':' + $clsid + $profile
$stockLayoutId = '0000045b'
$plainLayout = $langId + ':' + $stockLayoutId
$legacyTipIds = @(
    $langId + ':A001045B',
    $langId + ':E7A1045B',
    $langId + ':b000045b'
)
$profileRoot = 'HKCU:\Control Panel\International\User Profile'
$layoutRoot = 'HKCU:\Keyboard Layout'
$ctfRoot = 'HKCU:\Software\Microsoft\CTF'
$stateKey = 'HKCU:\Software\LiyanaSekara\Input'

if (-not $TipDll) {
    $TipDll = Join-Path $PSScriptRoot 'tip_x64.dll'
}
if (-not $ProfileTool) {
    $ProfileTool = Join-Path $PSScriptRoot 'liyanasekara-profile.exe'
}
if ($CleanSinhala -and $KeepExistingSinhala) {
    throw 'Choose either -CleanSinhala or -KeepExistingSinhala, not both.'
}

function Write-Backup {
    $dir = Join-Path $env:LOCALAPPDATA 'LiyanaSekara'
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $tagged = Join-Path $dir "input-backup-$stamp.reg"
    $keys = @(
        @{ RegistryPath = 'HKCU:\Control Panel\International\User Profile'; RegPath = 'HKCU\Control Panel\International\User Profile'; Suffix = '' },
        @{ RegistryPath = 'HKCU:\Keyboard Layout'; RegPath = 'HKCU\Keyboard Layout'; Suffix = '-layout' },
        @{ RegistryPath = 'HKCU:\Software\Microsoft\CTF'; RegPath = 'HKCU\Software\Microsoft\CTF'; Suffix = '-ctf' }
    )
    foreach ($key in $keys) {
        if (Test-Path $key.RegistryPath) {
            $destination = $tagged -replace '\.reg$', ($key.Suffix + '.reg')
            & reg.exe export $key.RegPath $destination /y | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "could not back up $($key.RegPath)" }
        }
    }
    return $tagged
}

function Restore-Backup([string] $path) {
    foreach ($backup in @($path, ($path -replace '\.reg$', '-layout.reg'), ($path -replace '\.reg$', '-ctf.reg'))) {
        if (Test-Path $backup) {
            & reg.exe import $backup | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "could not restore $backup" }
        }
    }
}

function Register-Tip([string] $dll) {
    if (-not (Test-Path $dll)) { throw "text service not found: $dll" }
    $regsvr = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
    $process = Start-Process -FilePath $regsvr -ArgumentList '/s', "`"$dll`"" -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "regsvr32 failed with $($process.ExitCode)" }
}

function Invoke-ProfileTool([string[]] $arguments) {
    if (-not (Test-Path $ProfileTool)) { throw "profile helper not found: $ProfileTool" }
    & $ProfileTool @arguments
    if ($LASTEXITCODE -ne 0) { throw "profile helper failed with exit code $LASTEXITCODE" }
}

function Get-LanguageTips {
    $si = Join-Path $profileRoot $langTag
    if (-not (Test-Path $si)) { return @() }
    $key = Get-Item $si
    return @($key.Property | Where-Object { $_ -like '*:*' })
}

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

function Remove-StaleKeyboardState([bool] $clean) {
    $substitutesPath = Join-Path $layoutRoot 'Substitutes'
    if (Test-Path $substitutesPath) {
        $substitutes = Get-Item $substitutesPath
        foreach ($name in @($stockLayoutId, 'A001045B', 'E7A1045B', 'b000045b')) {
            $value = $substitutes.GetValue($name)
            if ($name -ne $stockLayoutId -or $value -eq '00000409' -or $clean) {
                Remove-ItemProperty -Path $substitutesPath -Name $name -ErrorAction SilentlyContinue
            }
        }
    }

    $preloadPath = Join-Path $layoutRoot 'Preload'
    if (Test-Path $preloadPath) {
        $preload = Get-Item $preloadPath
        foreach ($name in @($preload.GetValueNames())) {
            $value = [string]$preload.GetValue($name)
            if ($value -in @('A001045B', 'E7A1045B', 'b000045b') -or
                ($clean -and $value -ieq $stockLayoutId)) {
                Remove-ItemProperty -Path $preloadPath -Name $name -ErrorAction SilentlyContinue
            }
        }
    }
}

function Restore-StockSinhalaPreload {
    $preloadPath = Join-Path $layoutRoot 'Preload'
    if (-not (Test-Path $preloadPath)) {
        New-Item -Path $preloadPath | Out-Null
    }
    $preload = Get-Item $preloadPath
    foreach ($name in @($preload.GetValueNames())) {
        if ([string]$preload.GetValue($name) -ieq $stockLayoutId) { return }
    }
    $indices = @($preload.GetValueNames() | Where-Object { $_ -match '^\d+$' } |
        ForEach-Object { [int]$_ })
    $next = 1
    if ($indices.Count -gt 0) { $next = ($indices | Measure-Object -Maximum).Maximum + 1 }
    Set-ItemProperty -Path $preloadPath -Name ([string]$next) -Value $stockLayoutId
}

function Get-StrayAssemblyItems {
    $order = Join-Path $ctfRoot ("SortOrder\AssemblyItem\0x" + $langId)
    if (-not (Test-Path $order)) { return @() }
    return @(Get-ChildItem $order -Recurse -ErrorAction SilentlyContinue |
        Where-Object {
            if ($_.PSChildName -notmatch '^\d{8}$') { return $false }
            $layout = $_.GetValue('KeyboardLayout')
            return ($layout -eq 0x045B045B)
        })
}

function Repair-TsfStores {
    foreach ($stray in (Get-StrayAssemblyItems)) {
        Remove-Item -Path $stray.PSPath -Recurse -Force
        Write-Output "removed stray Sinhala keyboard bookkeeping: $($stray.PSPath)"
    }
}

function Set-CleanPolicy([bool] $clean) {
    if (-not (Test-Path $stateKey)) {
        New-Item -Path $stateKey -Force | Out-Null
    }
    Set-ItemProperty -Path $stateKey -Name CleanSinhalaInputMethods -Value ([int]$clean)
}

function Get-CleanPolicy {
    if (Test-Path $stateKey) {
        $state = Get-ItemProperty -Path $stateKey -Name CleanSinhalaInputMethods -ErrorAction SilentlyContinue
        if ($null -ne $state) {
            return ([int]$state.CleanSinhalaInputMethods -ne 0)
        }
    }
    return $true
}

function Test-LanguageList([bool] $clean) {
    $tips = @(Get-LanguageTips)
    if (-not ($tips -contains $tipId)) { return $false }
    if ($clean -and ($tips.Count -ne 1 -or $tips[0] -ne $tipId)) { return $false }

    if ($clean) {
        if (@(Get-StrayAssemblyItems).Count -gt 0) { return $false }
        $substitutesPath = Join-Path $layoutRoot 'Substitutes'
        if (Test-Path $substitutesPath) {
            if ((Get-Item $substitutesPath).GetValue($stockLayoutId)) { return $false }
        }
        $preloadPath = Join-Path $layoutRoot 'Preload'
        if (Test-Path $preloadPath) {
            $preload = Get-Item $preloadPath
            foreach ($name in @($preload.GetValueNames())) {
                if ([string]$preload.GetValue($name) -ieq $stockLayoutId) { return $false }
            }
        }
    }
    return $true
}

if ($Normalize) {
    $clean = Get-CleanPolicy
    Remove-StaleKeyboardState $clean
    if (Test-LanguageList $clean) {
        if ($clean) { Repair-TsfStores }
        exit 0
    }
} else {
    $clean = -not $KeepExistingSinhala
}

if ($Remove) {
    $clean = Get-CleanPolicy
    $backup = Write-Backup
    $list = Get-WinUserLanguageList
    $entry = $list | Where-Object { $_.LanguageTag -eq $langTag }
    if ($null -ne $entry) {
        $remaining = @($entry.InputMethodTips | Where-Object {
            $_ -ne $tipId -and $_ -notin $legacyTipIds
        })
        if ($remaining.Count -eq 0) { $remaining = @($plainLayout) }
        Set-LanguageTips $remaining
    }
    Remove-StaleKeyboardState $false
    if ($clean) {
        Invoke-ProfileTool @('layout', $langId, '045B045B', 'on')
        Restore-StockSinhalaPreload
    }
    Remove-Item -Path $stateKey -Recurse -Force -ErrorAction SilentlyContinue
    Write-Output 'removed the LiyanaSekara input profile from the Sinhala language list'
    exit 0
}

if (-not $NoRegister -and -not $Normalize) {
    Register-Tip $TipDll
    Write-Output "registered $TipDll"
}

$backup = Write-Backup
Write-Output "backup $backup"

$existing = @(Get-LanguageTips | Where-Object { $_ -notin $legacyTipIds })
if ($clean) {
    $tips = @($tipId)
} else {
    $tips = @($existing + $tipId | Select-Object -Unique)
}

Set-LanguageTips $tips
Remove-StaleKeyboardState $clean
if ($clean) {
    Repair-TsfStores
}

$settled = $false
for ($wait = 0; $wait -lt 20; $wait++) {
    if (Test-LanguageList $clean) { $settled = $true; break }
    Start-Sleep -Milliseconds 500
}
if (-not $settled) {
    Restore-Backup $backup
    throw 'Windows did not settle on the LiyanaSekara Sinhala input profile.'
}
Set-CleanPolicy $clean

Write-Output 'language list now offers:'
$final = Get-WinUserLanguageList
$final | Where-Object { $_.LanguageTag -eq $langTag } |
    ForEach-Object { $_.InputMethodTips } |
    ForEach-Object { Write-Output "  $_" }
