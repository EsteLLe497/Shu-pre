$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build/cloud-lifecycle-tests' -Force | Out-Null
    $compileCommand = '"' + $vcvarsPath + '" >nul && cl /Isource /I. /nologo /EHsc /std:c++17 /Fe:.codex-build\cloud-lifecycle-tests\RuralCloudTests.exe /Fo:.codex-build\cloud-lifecycle-tests\ source\world\RuralWeather.cpp tests\RuralCloudTests.cpp'
    & $env:ComSpec /d /s /c $compileCommand
    if ($LASTEXITCODE -ne 0) { throw 'Cloud lifecycle test build failed.' }
    & '.codex-build/cloud-lifecycle-tests/RuralCloudTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Cloud lifecycle tests failed.' }
} finally { Pop-Location }
