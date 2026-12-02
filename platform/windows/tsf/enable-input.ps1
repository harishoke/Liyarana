# Makes LiyanaSekara the single Sinhala keyboard Windows offers.
#
# The identity is Windows' own Sinhala layout, KLID 0000045b. Nothing is invented
# here: an entry the system already knows, named "Sinhala" by the system, cannot
# pick up a second name or a duplicate stop in the switcher. The earlier designs
# both failed on that point - a text service profile is itself an input method, so
# the language could carry the service and a layout; a private layout id named
# "LiyanaSekara" made the language name a keyboard the system had never heard of,
# and Windows answered by re-adding the plain Sinhala layout next to it whenever
# its own bookkeeping looked inconsistent. That is the extra "Sinhala" keyboard
# that kept coming back.
#
# One per-user piece makes the stock layout serve a hook:
#
#   si -> 045B:0000045b
#
# is the one input method the Sinhala language carries, written through the
# PowerShell API (Get-WinUserLanguageList / Set-WinUserLanguageList) rather than
# by hand: the hand-written registry shape leaves stale TSF bookkeeping
# (SortOrder\AssemblyItem, Assemblies) that puts a second, nameless stop in
# Win+Space which no registry edit removes. One pass through the API rewrites
# every derived store consistently.
#
# No substitute entry is written, and the ones older versions wrote are swept.
# A substituted layout is how the switcher comes to list the SAME keyboard
# twice - once through the substitute ("Sinhala, US keyboard") and once as
# itself ("Sinhala, Sinhala keyboard") - and the hook never needed it: it does
# not read what the layout maps a key to, it decides the character itself and
# injects it as a Unicode event.
## Nothing else is ever added, not even for a moment. The private layout id
# (b000045b) and the text service from older versions are swept: neither is part
# of the product any more, and both are input methods in their own right.
#
# Windows reads the list when the language bar starts, so a sign-out (or a
# restart of ctfmon) may be needed before the change is visible.
#
# `-Remove` is the uninstall's half. The language entry is what the install put in
# the list, so it comes back out with the product: an uninstalled app has no
# business leaving a language behind that the user has no keyboard for. The stock
# layout is Windows' own and stays on the machine - adding Sinhala back is one
# keyboard away - but the list no longer names it. Every substitute and stray
# that ever carried a second keyboard is swept with it.

[CmdletBinding()]
param(
    [switch] $Remove,
    [switch] $Normalize
)

$ErrorActionPreference = 'Stop'

$langTag = 'si'
$langId = '045B'
$layoutId = '0000045b'
$keyboardTip = $langId + ':' + $layoutId
$retiredLayout = 'b000045b'

$profileRoot = 'HKCU:\Control Panel\International\User Profile'
$layoutRoot = 'HKCU:\Keyboard Layout'
$ctfRoot = 'HKCU:\Software\Microsoft\CTF'

function Write-Backup {
    $dir = Join-Path $env:LOCALAPPDATA 'LiyanaSekara'
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $tagged = Join-Path $dir "input-backup-$stamp.reg"
    & reg.exe export 'HKCU\Control Panel\International\User Profile' $tagged /y | Out-Null
    & reg.exe export 'HKCU\Keyboard Layout' ($tagged -replace '\.reg$', '-layout.reg') /y | Out-Null
    & reg.exe export 'HKCU\Software\Microsoft\CTF' ($tagged -replace '\.reg$', '-ctf.reg') /y | Out-Null
    return $tagged
}

function Restore-Backup([string] $path) {
    & reg.exe import $path | Out-Null
    & reg.exe import ($path -replace '\.reg$', '-layout.reg') | Out-Null
    & reg.exe import ($path -replace '\.reg$', '-ctf.reg') | Out-Null
}

# The language list as it is persisted, read straight from the profile store.
# The PowerShell API is not used here on purpose: in the first moments of a
# sign-in it can report the input methods as still empty while the store already
# holds them, and that transient lie used to send this script's heal path running
# at every boot - the very race that kept resurrecting a second keyboard. The
# registry does not have a settling period.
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
# reach those, and the stale ones are what showed a second keyboard.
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

# Every substitute this product ever wrote goes: the stock layout's (which made
# the switcher list the keyboard twice) and the retired private layout's (whose
# layout id no longer exists). Nothing replaces them.
function Remove-StaleSubstitutes {
    $substitutesPath = Join-Path $layoutRoot 'Substitutes'
    if (-not (Test-Path $substitutesPath)) { return }
    Remove-ItemProperty -Path $substitutesPath -Name $layoutId -ErrorAction SilentlyContinue
    Remove-ItemProperty -Path $substitutesPath -Name $retiredLayout -ErrorAction SilentlyContinue
}
# TSF's per-user keyboard bookkeeping for the Sinhala language. An assembly item
# that points at the raw Sinhala layout (0x045B045B) - or at anything that is not
# the substituted stock layout - is a second keyboard riding along. These strays
# are what the Settings page can keep showing after a re-registration race, and
# they sit in HKCU, where no elevation is needed to remove them.
function Get-StrayAssemblyItems {
    $order = Join-Path $ctfRoot ("SortOrder\AssemblyItem\0x" + $langId)
    if (-not (Test-Path $order)) { return @() }
    return @(Get-ChildItem $order -Recurse -ErrorAction SilentlyContinue |
        Where-Object {
            if ($_.PSChildName -notmatch '^\d{8}$') { return $false }
            $layout = $_.GetValue('KeyboardLayout')
            if ($null -eq $layout) { return $false }
            # 0xFC00045B is the stock layout seen through the substitute; every
            # other combination belongs to a keyboard this product does not own.
            return ($layout -ne 0xFC00045B)
        })
}

# Assemblies keys for our language, when their CLSID is not the CTF manager's:
# the leftovers of a text service that an older version registered.
function Get-StrayAssemblies {
    $root = Join-Path $ctfRoot ("Assemblies\0x" + $langId)
    if (-not (Test-Path $root)) { return @() }
    return @(Get-ChildItem $root -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.PSChildName -match '^\{[0-9A-Fa-f-]+\}$' -and
                       $_.PSChildName -ne '{34745C63-B2F0-4784-8B67-5E12C8701A31}' })
}

function Repair-TsfStores {
    foreach ($stray in (Get-StrayAssemblyItems)) {
        Remove-Item -Path $stray.PSPath -Recurse -Force
        Write-Output "removed stray Sinhala keyboard bookkeeping: $($stray.PSPath)"
    }
    foreach ($stray in (Get-StrayAssemblies)) {
        Remove-Item -Path $stray.PSPath -Recurse -Force
        Write-Output "removed retired text service bookkeeping: $($stray.PSPath)"
    }
}

# A private layout id of an older version is not part of the product. It is not a
# store Windows rebuilds, so removing it is enough; the installer removes the
# machine-wide half at the same time.
function Remove-RetiredLayout {
    $key = Join-Path $layoutRoot 'Preload'
    if (Test-Path $key) {
        $item = Get-Item $key
        foreach ($name in @($item.Property)) {
            if ($item.GetValue($name) -eq $retiredLayout) {
                Remove-ItemProperty -Path $key -Name $name -ErrorAction SilentlyContinue
            }
        }
    }
}

# The whole picture this script wants, in the stores that outlive it.
function Test-LanguageList {
    $tips = @(Get-LanguageTips)
    if ($tips.Count -ne 1 -or $tips[0] -ne $keyboardTip) { return $false }
    $substitutesPath = Join-Path $layoutRoot 'Substitutes'
    $substitutes = Get-Item $substitutesPath -ErrorAction SilentlyContinue
    if ($null -ne $substitutes -and $substitutes.Property -contains $layoutId) { return $false }
    return ((@(Get-StrayAssemblyItems).Count -eq 0) -and (@(Get-StrayAssemblies).Count -eq 0))
}

# Normalize is the hook's startup call: everything is checked, and only when
# something really has crept in - a re-registration race, an install that ran
# while ctfmon was down, the Windows fallback that adds a keyboard when the
# language looks empty - is the fix path run. A clean machine costs one
# PowerShell process and touches nothing.
if ($Normalize) {
    if (Test-LanguageList) { exit 0 }
}

if ($Remove) {
    # The entry goes through the same API the install used, so Windows maintains
    # the stores derived from it on the way out as it did on the way in. A list
    # that would be left empty keeps its language: an uninstall may not leave the
    # user with no keyboard at all.
    $backup = Write-Backup
    $list = Get-WinUserLanguageList
    $remaining = @($list | Where-Object { $_.LanguageTag -ne $langTag })
    if ($remaining.Count -eq 0) {
        Write-Output 'the Sinhala language is the only one in the list; leaving it so a keyboard remains'
    } else {
        Set-WinUserLanguageList $remaining -Force
        Write-Output 'the language list no longer carries the Sinhala language'
    }
    Remove-StaleSubstitutes
    Remove-RetiredLayout
    Repair-TsfStores
    exit 0
}

$backup = Write-Backup
Write-Output "backup $backup"

Remove-StaleSubstitutes
# One pass, straight to the final list. The write is only a real change when
# something is in fact wrong, and a real change is what makes Windows rebuild the
# derived stores. Nothing but the stock layout ever enters the list, so no
# rebuild can bring a second keyboard back.
Set-LanguageTips @($keyboardTip)
# The list write regenerates the preload bookkeeping around it, which can
# bring back a substitute entry an older version wrote; sweep it again so the
# switcher is left with exactly one keyboard under Sinhala.
Remove-StaleSubstitutes
Remove-RetiredLayout
Repair-TsfStores

# The list write settles asynchronously: the profile store can read back empty in
# the moments right after Set-WinUserLanguageList, which is not a failure - it is
# the update still landing. Give it a few seconds before judging; a genuinely
# failed heal does not recover on its own.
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
