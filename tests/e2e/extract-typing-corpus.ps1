# Turns the input/expected pairs in tests\typing_test.md into a tab-separated
# corpus for the real, fast human-like typing test.
#
#   .\extract-typing-corpus.ps1 -Out typing-corpus.txt

[CmdletBinding()]
param(
    [string] $Source = '',
    [Parameter(Mandatory = $true)]
    [string] $Out,

    [int] $MaxPhrases = 0
)

if (-not $Source) {
    $Source = Join-Path (Split-Path -Parent $PSScriptRoot) 'typing_test.md'
}

$kind = ''
$inFence = $false
$block = New-Object System.Collections.Generic.List[string]
$inputText = $null
$expectedText = $null
$phrases = New-Object System.Collections.Generic.List[object]
$paragraphFixes = @(
    @('Laga', 'Lazga'),
    @('nidahaswa', 'nidhahaswa'),
    @('aadhunika', 'aadhhunika'),
    @('pAwAthwuweeya', 'pAwAthwuuweeya'),
    @('saaxsktruthika', 'saaxskruthika'),
    @('qhuHkhitha', 'quHkhitha')
)

foreach ($line in (Get-Content $Source -Encoding UTF8)) {
    if ($line -match '^###\s+Helakuru Phonetic') {
        $kind = 'input'
        $inFence = $false
        continue
    }
    if ($line -match '^###\s+Sinhala Unicode') {
        $kind = 'expected'
        $inFence = $false
        continue
    }
    if ($line -match '^###\s+') {
        $kind = ''
        $inFence = $false
        continue
    }
    if ($line -match '^```') {
        if (-not $kind) { continue }
        if (-not $inFence) {
            $block.Clear()
            $inFence = $true
        } else {
            $inFence = $false
            $text = ($block -join "`n").Trim()
            if ($kind -eq 'input') {
                $inputText = $text
                foreach ($fix in $paragraphFixes) {
                    $inputText = $inputText.Replace($fix[0], $fix[1])
                }
            } else {
                $expectedText = $text
            }
            if ($null -ne $inputText -and $null -ne $expectedText) {
                if (-not $inputText -or -not $expectedText) {
                    throw 'Each typing fixture pair must have non-empty input and expected text.'
                }
                $phrases.Add([pscustomobject]@{
                    Input = $inputText
                    Expected = $expectedText
                })
                $inputText = $null
                $expectedText = $null
            }
        }
        continue
    }
    if ($inFence) {
        $block.Add($line)
    }
}

if ($null -ne $inputText -or $null -ne $expectedText) {
    throw 'The typing fixture has an input without a matching expected output.'
}
if ($phrases.Count -eq 0) {
    throw "No input/expected pairs found in $Source"
}
if ($MaxPhrases -gt 0 -and $phrases.Count -gt $MaxPhrases) {
    $phrases = $phrases.GetRange(0, $MaxPhrases)
}

$rows = foreach ($phrase in $phrases) {
    $phrase.Input + "`t" + $phrase.Expected
}
$rows | Set-Content -Path $Out -Encoding UTF8
Write-Output ('corpus: ' + $phrases.Count + ' input/expected pair(s) from ' +
    (Split-Path -Leaf $Source) + ' -> ' + $Out)
