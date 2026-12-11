$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build/ui-tests/runtime' -Force | Out-Null
    $compileCommand = '"' + $vcvarsPath + '" >nul && cl /Isource /I. /nologo /EHsc /std:c++17 /utf-8 /Fe:.codex-build\ui-tests\TitleUiTests.exe /Fo:.codex-build\ui-tests\ /Fd:.codex-build\ui-tests\test.pdb source\title\TitleUiSettings.cpp source\title\TitleUiAnimation.cpp tests\TitleUiTests.cpp'
    & $env:ComSpec /d /s /c $compileCommand
    if ($LASTEXITCODE -ne 0) { throw 'Title UI test build failed.' }
    Push-Location '.codex-build/ui-tests/runtime'
    try {
        & '../TitleUiTests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'Title UI tests failed.' }
    } finally { Pop-Location }
} finally { Pop-Location }
