$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools (v143) were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build' -Force | Out-Null
    $compileCommand = '"' + $vcvarsPath + '" >nul && cl /Isource /nologo /EHsc /std:c++17 /utf-8 /Fe:.codex-build\ClipSequenceTests.exe /Fo:.codex-build\ tests\ClipSequenceTests.cpp && .codex-build\ClipSequenceTests.exe'
    & $env:ComSpec /d /s /c $compileCommand
    if ($LASTEXITCODE -ne 0) { throw 'Clip sequence tests failed.' }
} finally { Pop-Location }
