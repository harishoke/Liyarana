# Runs on the developer's machine, for the case a runner cannot cover: a real
# desktop session, where typing can be driven through the installed hook end to
# end. Everything it touches is inside tests\sandbox\share; the sandbox is a
# throwaway Windows whose only door is that folder, and its window closes
# itself when the run ends.
#
#   .\run-on-host.ps1 -Installer C:\path\to\LiyanaSekara-0.6.0-setup.exe
#
# The checks are tests\e2e\verify-install.ps1 - the same script the workflows
# run - so a pass here and a pass on the runner mean the same thing.

param(
    [Parameter(Mandatory = $true)]
    [string] $Installer,

    # platform\windows\hook\test\build\typing_e2e.exe unless said otherwise.
    [string] $TypingExe = '',

    # Optional tab-separated input/expected corpus for a focused typing run.
    [string] $TypingCorpus = ''
)

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = (Resolve-Path (Join-Path $here '..\..')).Path
$verify = Join-Path $repo 'tests\e2e\verify-install.ps1'
$share = Join-Path $here 'share'
New-Item -ItemType Directory -Force -Path $share | Out-Null

if (-not $TypingExe) {
    $TypingExe = Join-Path $repo 'platform\windows\hook\test\build\typing_e2e.exe'
}
if ($TypingCorpus -and -not (Test-Path $TypingCorpus)) {
    throw "typing corpus not found: $TypingCorpus"
}

Remove-Item (Join-Path $share 'results.txt') -ErrorAction SilentlyContinue

# Copied by path, not by name: the installer often already sits in the share,
# and Copy-Item refuses to overwrite a file with itself.
foreach ($file in @($Installer, $verify, $TypingExe)) {
    if (-not (Test-Path $file)) {
        Write-Output ('  not copied (missing): ' + $file)
        continue
    }
    $source = (Resolve-Path $file).Path
    if ((Split-Path -Parent $source) -ne $share) {
        Copy-Item $source $share -Force
    }
}
if ($TypingCorpus) {
    Copy-Item (Resolve-Path $TypingCorpus).Path (Join-Path $share 'typing-corpus.txt') -Force
}
Copy-Item (Join-Path $here 'run-tests.ps1') $share -Force
if (-not (Test-Path (Join-Path $share 'typing_e2e.exe'))) {
    Write-Output 'no typing harness in the share: the run will check everything but typing'
}

Write-Output 'starting the sandbox (its window closes itself when the run ends)...'
Start-Process "$env:WINDIR\System32\WindowsSandbox.exe" -ArgumentList (Join-Path $here 'liyanasekara-test.wsb')

$results = Join-Path $share 'results.txt'
for ($wait = 0; $wait -lt 240; $wait++) {
    Start-Sleep -Seconds 5
    if (Test-Path $results) {
        $done = (Get-Content $results -Raw) -match 'RESULT: (PASS|FAIL)'
        if ($done) { break }
    }
    Write-Output ('  waiting... ' + ($wait * 5) + 's')
}

if (-not (Test-Path $results) -or (Get-Content $results -Raw) -notmatch 'RESULT: (PASS|FAIL)') {
    Write-Output 'the sandbox did not report back within 20 minutes'
    exit 1
}

Get-Content $results -Encoding UTF8
if ((Get-Content $results -Raw) -match 'RESULT: PASS') { exit 0 } else { exit 1 }
