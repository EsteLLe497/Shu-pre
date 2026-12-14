$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = & $vswherePath -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio 2022 C++ tools (v143) were not found.' }
$vcvarsPath = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Path '.codex-build' -Force | Out-Null
    $sources = 'tests\PoseOverlayTests.cpp source\editor\preview\PoseOverlay.cpp ' +
        'imgui\imgui.cpp imgui\imgui_draw.cpp imgui\imgui_widgets.cpp imgui\imgui_tables.cpp'
    $compile = '"' + $vcvarsPath + '" >nul && cl /nologo /EHsc /utf-8 /std:c++17 /MT /I. /Isource ' +
        '/Fo.codex-build\ /Fe:.codex-build\PoseOverlayTests.exe ' + $sources + ' user32.lib gdi32.lib imm32.lib'
    & $env:ComSpec /d /s /c $compile
    if ($LASTEXITCODE -ne 0) { throw 'Pose overlay build failed.' }
    & .\.codex-build\PoseOverlayTests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Pose overlay tests failed.' }
} finally { Pop-Location }
