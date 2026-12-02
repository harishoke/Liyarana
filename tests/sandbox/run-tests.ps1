# Runs INSIDE the Windows Sandbox, the moment it signs in. Nothing here can
# reach the developer's session: the sandbox is a throwaway Windows whose only
# door is the mapped share folder.
#
# What it proves, in the order a user would experience it:
#   1. the installer installs silently, and the language list ends up with
#      exactly one Sinhala keyboard - the stock layout, no substitute;
#   2. the tray host is running;
#   3. the settings window starts (the separate Slint process);
#   4. typing in a real editor through the real input path produces Sinhala.
#
# Every step appends to share\results.txt on the host, whatever happens; the
# last line is always RESULT: PASS or RESULT: FAIL. The sandbox shuts itself
# down at the end, closing its window with it.

$ErrorActionPreference = 'Continue'
$share = 'C:\Users\WDAGUtilityAccount\Desktop\share'
$results = Join-Path $share 'results.txt'
$PASS = $true

function Step($text) {
    Add-Content -Path $results -Value $text -Encoding UTF8
    Write-Output $text
}

function Check($what, $ok, $detail) {
    if ($ok) {
        Step ("  ok: " + $what)
    } else {
        $script:PASS = $false
        Step ("  FAIL: " + $what + " -- " + $detail)
    }
}

Set-Content -Path $results -Value ("sandbox test started " + (Get-Date -Format T)) -Encoding UTF8

# A picture of the sandbox desktop, for the share folder: if a step stalls on a
# dialog, the shot says which one. The sandbox desktop holds nothing but this
# test, so the capture is ours to take.
function Shot($name) {
    try {
        Add-Type -AssemblyName System.Windows.Forms, System.Drawing
        $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bitmap = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
        $bitmap.Save((Join-Path $share ($name + '.png')), [System.Drawing.Imaging.ImageFormat]::Png)
        $graphics.Dispose(); $bitmap.Dispose()
    } catch { }
}

# ---------------------------------------------------------------- 1. install
$installer = Get-ChildItem $share -Filter '*-setup.exe' | Select-Object -First 1
if ($null -eq $installer) {
    Step 'FAIL: no *-setup.exe in the share folder'
    exit 1
}
Step ("installing " + $installer.Name + " silently")
Step 'launching the installer'
$installDone = Join-Path $share 'install-done.txt'
Remove-Item $installDone -ErrorAction SilentlyContinue
$install = Start-Process -FilePath $installer.FullName -ArgumentList '/SILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru
$waited = 0
while (-not $install.HasExited -and $waited -lt 60) {
    Start-Sleep -Seconds 2
    $waited += 2
    if ($waited % 20 -eq 0) { Shot ('install-' + $waited + 's') }
}
if (-not $install.HasExited) {
    Shot 'install-stalled'
    Step 'FAIL: the installer did not finish in two minutes; a dialog may be waiting'
    $script:PASS = $false
    Stop-Process -Id $install.Id -Force -ErrorAction SilentlyContinue
} else {
    $install.Refresh()
    Check "installer exited zero" ($install.ExitCode -eq 0) ("exit code " + $install.ExitCode)
}

Start-Sleep -Seconds 3

$app = 'C:\Program Files\LiyanaSekara'
Check "hook installed" (Test-Path (Join-Path $app 'liyanasekara-hook.exe')) 'liyanasekara-hook.exe missing'
Check "settings installed" (Test-Path (Join-Path $app 'liyanasekara-settings.exe')) 'liyanasekara-settings.exe missing'

# ------------------------------------------------------- 2. language identity
Step 'language list:'
$list = Get-WinUserLanguageList
$si = @($list | Where-Object { $_.LanguageTag -eq 'si' })
Check "the Sinhala language exists" ($si.Count -eq 1) ($list.LanguageTag -join ', ')
$tips = @($si[0].InputMethodTips)
Check "Sinhala carries exactly one keyboard" ($tips.Count -eq 1 -and $tips[0] -eq '045B:0000045B') ($tips -join ', ')
foreach ($tip in $tips) { Step ("  tip: " + $tip) }

$substitutes = Get-Item 'HKCU:\Keyboard Layout\Substitutes' -ErrorAction SilentlyContinue
$substitutesLeft = @()
if ($null -ne $substitutes) {
    $substitutesLeft = @($substitutes.Property | Where-Object { $_ -match '045b' })
}
Check "no substitute entries for the Sinhala layout" ($substitutesLeft.Count -eq 0) ($substitutesLeft -join ', ')

$clsid = Get-Item 'HKLM:\SOFTWARE\Classes\CLSID\{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}' -ErrorAction SilentlyContinue
$clsid32 = Get-Item 'HKLM:\SOFTWARE\Classes\WOW6432Node\CLSID\{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}' -ErrorAction SilentlyContinue
Check "no text service registration left" ($null -eq $clsid -and $null -eq $clsid32) 'the old TSF CLSID is still registered'

# ------------------------------------------------------------ 3. tray host
Start-Sleep -Seconds 2
$hook = Get-Process liyanasekara-hook -ErrorAction SilentlyContinue
Check "the tray host is running" ($null -ne $hook) 'liyanasekara-hook.exe is not running'

# ------------------------------------------------------- 4. settings window
Step 'starting the settings window'
$settings = Start-Process -FilePath (Join-Path $app 'liyanasekara-settings.exe') -PassThru
Start-Sleep -Seconds 6
$settings.Refresh()
$alive = -not $settings.HasExited
$settingsLog = Join-Path $env:LOCALAPPDATA 'LiyanaSekara\settings.log'
if (Test-Path $settingsLog) {
    Copy-Item $settingsLog (Join-Path $share 'settings.log') -Force
    Get-Content $settingsLog -Encoding UTF8 | ForEach-Object { Step ('  settings.log: ' + $_) }
}
Check "the settings window stays up" $alive ('the process exited with code ' + $settings.ExitCode)
if ($alive) {
    Stop-Process -Id $settings.Id -Force
}

# ------------------------------------------- 5. typing through the real path
# The hook ignores injected keys unless it is told to expect them, and the
# installer starts it without that allowance - so the test restarts the host
# with the test flag, exactly the way the automated typing tests always have.
Step 'restarting the host with the test allowance'
Stop-Process -Name liyanasekara-hook -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 2
$env:LIYANASEKARA_ALLOW_INJECTED = '1'
Start-Process -FilePath (Join-Path $app 'liyanasekara-hook.exe')
Start-Sleep -Seconds 3

Add-Type -Namespace Liya -Name Native -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr window);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, System.UIntPtr extra);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern System.IntPtr FindWindowW(string Class, string Title);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern System.IntPtr FindWindowExW(System.IntPtr parent, System.IntPtr after, string Class, string Title);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern int SendMessageW(System.IntPtr window, uint message, System.IntPtr word, System.IntPtr text);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool PostMessageW(System.IntPtr window, uint message, System.IntPtr word, System.IntPtr longParameter);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern System.IntPtr LoadKeyboardLayoutW(string layout, uint flags);
"@

function Type-Keys([string]$text) {
    foreach ($ch in $text.ToCharArray()) {
        $vk = [byte][char]::ToUpperInvariant($ch)
        [Liya.Native]::keybd_event($vk, 0, 0, [UIntPtr]::Zero)
        [Liya.Native]::keybd_event($vk, 0, 2, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 40
    }
}

Step 'typing amma into notepad'
$editor = Start-Process notepad -PassThru
Check "notepad started" ($null -ne $editor) 'Start-Process notepad returned nothing'
$notepad = [IntPtr]::Zero
for ($tries = 0; $tries -lt 20 -and $notepad -eq [IntPtr]::Zero; $tries++) {
    Start-Sleep -Milliseconds 500
    $notepad = [Liya.Native]::FindWindowW('Notepad', $null)
}
Check "notepad window appeared" ($notepad -ne [IntPtr]::Zero) 'FindWindow found no Notepad after ten seconds'
$edit = [Liya.Native]::FindWindowExW($notepad, [IntPtr]::Zero, 'Edit', $null)
Check "notepad has a text area" ($edit -ne [IntPtr]::Zero) 'FindWindowEx found no Edit control'

# Ask notepad to take the Sinhala keyboard, the way the language bar does.
$sinhala = [Liya.Native]::LoadKeyboardLayoutW('0000045b', 1)
[Liya.Native]::PostMessageW($notepad, 0x0050, [IntPtr]::Zero, $sinhala) | Out-Null
Start-Sleep -Seconds 2
[Liya.Native]::SetForegroundWindow($notepad) | Out-Null
Start-Sleep -Seconds 2

Type-Keys 'amma '
Start-Sleep -Seconds 3

$length = [Liya.Native]::SendMessageW($edit, 0x000E, [IntPtr]::Zero, [IntPtr]::Zero)
$buffer = New-Object System.StringBuilder ($length + 1)
[Liya.Native]::SendMessageW($edit, 0x000D, [IntPtr]($length + 1), $buffer) | Out-Null
$typed = $buffer.ToString()
Step ("notepad holds: " + $typed)
Check "amma types as the Sinhala word" ($typed.Trim() -eq ([char]0x0D85 + [string][char]0x0DB8 + [char]0x0DCA + [char]0x0DB8 + [char]0x0DCF)) ("got '" + $typed + "'")

# -------------------------------------------------------------- wrap it up
$hookLog = Join-Path $env:LOCALAPPDATA 'LiyanaSekara\hook.log'
if (Test-Path $hookLog) {
    Copy-Item $hookLog (Join-Path $share 'hook.log') -Force
}
if ($PASS) {
    Add-Content -Path $results -Value 'RESULT: PASS' -Encoding UTF8
} else {
    Add-Content -Path $results -Value 'RESULT: FAIL' -Encoding UTF8
}
Write-Output ('RESULT: ' + $(if ($PASS) { 'PASS' } else { 'FAIL' }))

# Close the cage behind us: the sandbox window goes with it.
Start-Process shutdown -ArgumentList '/s', '/t', '5', '/c', 'LiyanaSekara sandbox test finished'
