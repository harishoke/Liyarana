# Runs INSIDE the Windows Sandbox, the moment it signs in. Nothing here can
# reach the developer's session: the sandbox is a throwaway Windows whose only
# door is the mapped share folder.
#
# It starts tests\e2e\verify-install.ps1 - the same checks the workflows run on
# a runner - against the setup in the share, and shuts the sandbox down at the
# end, closing its window with it.

$share = 'C:\Users\WDAGUtilityAccount\Desktop\share'
$results = Join-Path $share 'results.txt'

function Finish($code) {
    Start-Process shutdown -ArgumentList '/s', '/t', '5', '/c', 'LiyanaSekara sandbox test finished'
    exit $code
}

$installer = Get-ChildItem $share -Filter '*-setup.exe' |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if ($null -eq $installer) {
    Set-Content -Path $results -Value @('FAIL: no *-setup.exe in the share folder', 'RESULT: FAIL') -Encoding UTF8
    Finish 1
}

$verify = Join-Path $share 'verify-install.ps1'
if (-not (Test-Path $verify)) {
    Set-Content -Path $results -Value @('FAIL: verify-install.ps1 is not in the share folder', 'RESULT: FAIL') -Encoding UTF8
    Finish 1
}

$typing = Join-Path $share 'typing_e2e.exe'
$arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $verify,
               '-Installer', $installer.FullName, '-ResultsFile', $results)
if (Test-Path $typing) {
    $arguments += @('-TypingExe', $typing)
}
$corpus = Join-Path $share 'typing-corpus.txt'
if (Test-Path $corpus) {
    $arguments += @('-TypingCorpus', $corpus)
}

& powershell @arguments
$code = $LASTEXITCODE

# Whatever happened above, the host waits for a verdict and this file is the
# only way it hears one.
$text = ''
if (Test-Path $results) { $text = Get-Content $results -Raw -Encoding UTF8 }
if ($text -notmatch 'RESULT: (PASS|FAIL)') {
    Add-Content -Path $results -Value ('RESULT: FAIL') -Encoding UTF8
    $code = 1
}

Finish $code
