$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools (v143) were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
$sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
$sdk = Get-ChildItem -LiteralPath $sdkRoot -Directory | Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' -and (Test-Path (Join-Path $_.FullName 'cppwinrt\winrt\base.h')) } | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (-not $sdk) { throw 'Windows SDK / C++ WinRT headers were not found.' }
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build' -Force | Out-Null
    $sources = 'source\animation\rig\HumanoidRig.cpp source\animation\rig\RigProfile.cpp tests\RigTests.cpp'
    $command = '"' + $vcvarsPath + '" >nul && cl /nologo /EHsc /std:c++17 /utf-8 /I. /Isource /I"' +
        (Join-Path $sdk.FullName 'cppwinrt') + '" /Fo.codex-build\ /Fe:.codex-build\RigTests.exe ' +
        $sources + ' assimp-vc143-mt.lib'
    & $env:ComSpec /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw 'Rig test build failed.' }
    $oldPath = $env:PATH
    try {
        $env:PATH = "$projectRoot;$oldPath"
        & .\.codex-build\RigTests.exe
        if ($LASTEXITCODE -ne 0) { throw 'Rig tests failed.' }
    } finally { $env:PATH = $oldPath }
} finally { Pop-Location }
