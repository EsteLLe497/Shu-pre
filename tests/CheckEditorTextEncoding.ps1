$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$utf8 = [Text.UTF8Encoding]::new($false, $true)

foreach ($relative in @('source/editor/SceneEditor.cpp', 'source/world/SkyDome.cpp')) {
    $path = Join-Path $root $relative
    $bytes = [IO.File]::ReadAllBytes($path)
    # Decode strictly: never accept a lossy replacement character.
    $text = $utf8.GetString($bytes)
    if ($text.Contains([char]0xfffd)) { throw "Replacement character in $relative" }
    if ($text -match 'u8"[^"\r\n]*\?{2,}') { throw "Corrupted Japanese UI string in $relative" }
    if ($bytes.Length -lt 3 -or $bytes[0] -ne 0xef -or $bytes[1] -ne 0xbb -or $bytes[2] -ne 0xbf) {
        throw "Missing UTF-8 BOM in $relative"
    }
}

$editor = $utf8.GetString([IO.File]::ReadAllBytes((Join-Path $root 'source/editor/SceneEditor.cpp')))
# Construct the original Japanese labels with ASCII-only test source so the
# check itself is independent of the invoking PowerShell code page.
foreach ($codepoints in @(@(0x30b7,0x30fc,0x30f3,0x30a8,0x30c7,0x30a3,0x30bf,0x30fc), @(0x7a7a,0x3068,0x6642,0x9593))) {
    $label = -join ($codepoints | ForEach-Object { [char]$_ })
    if (-not $editor.Contains($label)) { throw 'A core Japanese editor label is missing.' }
}
Write-Host 'Editor Japanese text is valid UTF-8; core labels and weather strings are intact.'
