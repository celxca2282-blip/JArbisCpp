@echo off
chcp 65001 >nul
cd /d "%~dp0.."
if not exist "build\Release\jarbis.exe" (
    echo Сначала соберите: scripts\setup.bat
    pause
    exit /b 1
)
set "SLIM_ARG="
if /I "%~1"=="slim" set "SLIM_ARG=-Slim"
if /I "%~1"=="-slim" set "SLIM_ARG=-Slim"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make_release_zip.ps1" -Root "%CD%" %SLIM_ARG%
pause
