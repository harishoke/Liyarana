# Runs on the developer's machine. Everything it touches is inside the share
# folder; the sandbox does the rest, and the only thing that appears on the
# desktop is the sandbox's own window while the test runs.
#
#   .\run-on-host.ps1 -Installer C:\path\to\LiyanaSekara-0.5.1-setup.exe
#
# It copies the installer and the in-sandbox script into tests\sandbox\share,
# starts the sandbox, waits for the results file to appear, and prints it.

param(
    [Parameter(Mandatory = $true)]
    [string] $Installer
)

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$share = Join-Path $here 'share'
New-Item -ItemType Directory -Force -Path $share | Out-Null

Remove-Item (Join-Path $share 'results.txt') -ErrorAction SilentlyContinue
Remove-Item (Join-Path $share 'hook.log') -ErrorAction SilentlyContinue
if ((Resolve-Path $Installer).Path -ne (Join-Path $share (Split-Path -Leaf $Installer))) {
    Copy-Item $Installer $share -Force
}
Copy-Item (Join-Path $here 'run-tests.ps1') $share -Force

Write-Output 'starting the sandbox (its window closes itself when the test ends)...'
Start-Process "$env:WINDIR\System32\WindowsSandbox.exe" -ArgumentList (Join-Path $here 'liyanasekara-test.wsb')

$results = Join-Path $share 'results.txt'
for ($wait = 0; $wait -lt 180; $wait++) {
    Start-Sleep -Seconds 5
    if (Test-Path $results) {
        $done = (Get-Content $results -Raw) -match 'RESULT: (PASS|FAIL)'
        if ($done) { break }
    }
    Write-Output ('  waiting... ' + ($wait * 5) + 's')
}

if (-not (Test-Path $results)) {
    Write-Output 'the sandbox did not report back within 15 minutes'
    exit 1
}

Get-Content $results -Encoding UTF8
$hookLog = Join-Path $share 'hook.log'
if (Test-Path $hookLog) {
    Write-Output '--- hook.log tail ---'
    Get-Content $hookLog -Tail 20 -Encoding UTF8
}
if ((Get-Content $results -Raw) -match 'RESULT: PASS') { exit 0 } else { exit 1 }
