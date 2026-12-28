$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools (v143) were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build' -Force | Out-Null
    $sources = 'tests\SkirtClothTests.cpp source\animation\SkirtCloth.cpp'
    $compile = '"' + $vcvarsPath + '" >nul && cl /nologo /EHsc /utf-8 /std:c++17 /I. /Isource ' +
        '/Fo.codex-build\ /Fe:.codex-build\SkirtClothTests.exe ' + $sources + ' assimp-vc143-mt.lib'
    & $env:ComSpec /d /s /c $compile
    if ($LASTEXITCODE -ne 0) { throw 'Skirt test build failed.' }
    $oldPath = $env:Path
    try {
        $env:Path = "$projectRoot;$oldPath"
        & .\.codex-build\SkirtClothTests.exe
        if ($LASTEXITCODE -ne 0) { throw 'Skirt tests failed.' }
    } finally { $env:Path = $oldPath }
} finally { Pop-Location }
