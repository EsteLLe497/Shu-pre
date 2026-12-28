@echo off
setlocal

rem 素材の相対パスが通るように、このファイルのあるフォルダーで起動する。
pushd "%~dp0" || exit /b 1

rem Use the newest standard build. Ignore temporary test executables.
set "previewExe=x64\Debug\GM31_Game.exe"
if not exist "%previewExe%" set "previewExe=x64\Release\GM31_Game.exe"
if exist "x64\Debug\GM31_Game.exe" if exist "x64\Release\GM31_Game.exe" (
    powershell.exe -NoProfile -NonInteractive -Command "if ((Get-Item -LiteralPath 'x64\Release\GM31_Game.exe').LastWriteTimeUtc -gt (Get-Item -LiteralPath 'x64\Debug\GM31_Game.exe').LastWriteTimeUtc) { exit 2 }"
    if errorlevel 2 set "previewExe=x64\Release\GM31_Game.exe"
)
if not exist "%previewExe%" (
    echo GM31_Game.exe was not found. Build the x64 project in Visual Studio first.
    pause
    popd
    exit /b 1
)

start "" "%CD%\%previewExe%" --preview
if errorlevel 1 (
    echo Could not start GM31 Asset Preview.
    pause
    popd
    exit /b 1
)

popd
