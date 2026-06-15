@echo off
chcp 65001 >nul
cd /d "%~dp0"

set "ROOT=%~dp0"

if not exist ".env" (
    if exist "%ROOT%..\JArbis\.env" copy "%ROOT%..\JArbis\.env" ".env" >nul
    else if exist "C:\JArbis\.env" copy "C:\JArbis\.env" ".env" >nul
    else if exist ".env.example" copy ".env.example" ".env" >nul
)

REM Гибрид: Python HUD + C++ core-server
if exist "%ROOT%..\JArbis\launch_hybrid.bat" (
    call "%ROOT%..\JArbis\launch_hybrid.bat" %*
    exit /b %ERRORLEVEL%
)
if exist "C:\JArbis\launch_hybrid.bat" (
    call "C:\JArbis\launch_hybrid.bat" %*
    exit /b %ERRORLEVEL%
)

if exist "build\Release\jarbis.exe" (
    echo Python JArbis не найден. Только C++ core-server...
    start "" /B "build\Release\jarbis.exe" --core-server
    echo Установите Python GUI: git clone JArbis рядом с JArbisC++
    pause
    exit /b 1
)

echo Соберите C++: scripts\setup.bat
pause
