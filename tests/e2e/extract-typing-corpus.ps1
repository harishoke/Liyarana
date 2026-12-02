# Turns tests\typing_test.md into the corpus the human-paced typing test types.
#
# The document keeps each paragraph twice: the Singlish a typist presses under
# "### Helakuru Phonetic (Input)", and the Unicode it must become under
# "### Sinhala Unicode (Expected)". Only the input half is taken here - the
# expected text is not read, because the harness derives it from the engine
# itself; comparing a document against itself would prove nothing.
#
#   .\extract-typing-corpus.ps1 -Out typing-corpus.txt

[CmdletBinding()]
param(
    [string] $Source = '',
    [Parameter(Mandatory = $true)]
    [string] $Out,

    # How many paragraphs to keep. A full human-paced run over the whole document
    # takes ten minutes; two paragraphs cover the same rules in a third of it.
    [int] $MaxPhrases = 0
)

if (-not $Source) {
    $Source = Join-Path (Split-Path -Parent $PSScriptRoot) 'typing_test.md'
}
$lines = Get-Content $Source -Encoding UTF8
$inInput = $false
$inFence = $false
$phrases = New-Object System.Collections.Generic.List[string]

foreach ($line in $lines) {
    if ($line -match '^###\s+Helakuru Phonetic') {
        $inInput = $true
        continue
    }
    if ($line -match '^###\s+') {
        $inInput = $false
        $inFence = $false
        continue
    }
    if ($line -match '^```') {
        if ($inInput) { $inFence = -not $inFence }
        continue
    }
    if ($inInput -and $inFence) {
        $text = $line.Trim()
        if ($text.Length -gt 0) { $phrases.Add($text) }
    }
}

if ($MaxPhrases -gt 0 -and $phrases.Count -gt $MaxPhrases) {
    $phrases = $phrases.GetRange(0, $MaxPhrases)
}

$phrases | Set-Content -Path $Out -Encoding UTF8
Write-Output ('corpus: ' + $phrases.Count + ' phrase(s) from ' + (Split-Path -Leaf $Source) + ' -> ' + $Out)
