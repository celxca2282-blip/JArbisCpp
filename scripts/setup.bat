@echo off
chcp 65001 >nul
cd /d "%~dp0.."
set "ROOT=%CD%"

echo JArbis C++ setup...

if not exist ".env" (
    if exist "C:\JArbis\.env" (
        copy /Y "C:\JArbis\.env" ".env" >nul
        echo Скопирован .env из C:\JArbis
    ) else (
        copy /Y ".env.example" ".env" >nul
        echo Создан .env — добавьте OPENAI_API_KEY
    )
)

if not exist "data\scenarios.json" (
    if exist "C:\JArbis\data\scenarios.json" (
        copy /Y "C:\JArbis\data\scenarios.json" "data\scenarios.json" >nul
        echo Скопирован scenarios.json
    )
)

set "CMAKE=cmake"
where cmake >nul 2>&1
if errorlevel 1 (
    if exist "C:\Program Files\CMake\bin\cmake.exe" (
        set "CMAKE=C:\Program Files\CMake\bin\cmake.exe"
    ) else (
        echo CMake не найден. Установите: https://cmake.org/download/
        pause
        exit /b 1
    )
)

REM Проверка: установлен ли компилятор C++ в Visual Studio
set "HAS_CPP=0"
if exist "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC" set "HAS_CPP=1"
if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC" set "HAS_CPP=1"
if "%HAS_CPP%"=="0" (
    echo.
    echo [ОШИБКА] Visual Studio есть, но компилятор C++ НЕ установлен.
    echo.
    echo 1. Откройте "Visual Studio Installer"
    echo 2. Нажмите "Изменить" у Visual Studio Community
    echo 3. Отметьте: "Разработка классических приложений на C++"
    echo 4. Установите и перезапустите этот скрипт
    echo.
    start "" "C:\Program Files (x86)\Microsoft Visual Studio\Installer\setup.exe"
    pause
    exit /b 1
)

if exist "build\CMakeCache.txt" del /q "build\CMakeCache.txt" 2>nul
if exist "build\CMakeFiles" rmdir /s /q "build\CMakeFiles" 2>nul

echo CMake configure...
set "CUDA_FLAG="
if /I "%JARBIS_WHISPER_CUDA%"=="1" set "CUDA_FLAG=-DJARBIS_WHISPER_CUDA=ON"
if /I "%JARBIS_WHISPER_CUDA%"=="ON" set "CUDA_FLAG=-DJARBIS_WHISPER_CUDA=ON"
if defined CUDA_FLAG echo Whisper CUDA: ON
"%CMAKE%" -S "%ROOT%" -B "%ROOT%\build" -G "Visual Studio 18 2026" -A x64 %CUDA_FLAG%
if errorlevel 1 (
    echo Пробую Visual Studio 17 2022...
    "%CMAKE%" -S "%ROOT%" -B "%ROOT%\build" -G "Visual Studio 17 2022" -A x64 %CUDA_FLAG%
)
if errorlevel 1 (
    echo Пробую генератор по умолчанию...
    "%CMAKE%" -S "%ROOT%" -B "%ROOT%\build" %CUDA_FLAG%
)
if errorlevel 1 (
    echo.
    echo Не удалось настроить проект. См. сообщения выше.
    pause
    exit /b 1
)

echo Сборка Release...
"%CMAKE%" --build "%ROOT%\build" --config Release
if errorlevel 1 (
    echo Ошибка сборки.
    pause
    exit /b 1
)

echo.
echo Лёгкие зависимости голоса (piper + vosk dll, ~40 МБ)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\scripts\download_voice_deps.ps1" -Root "%ROOT%" -EssentialsOnly
if errorlevel 1 (
    echo Предупреждение: piper/vosk dll не скачались. Запустите scripts\download_voice_deps.ps1 -EssentialsOnly
)

echo.
echo Готово: build\Release\jarbis.exe
echo.
echo Модели Whisper/Vosk (~500+ МБ) НЕ качаются автоматически.
echo   В гибриде Python использует C:\JArbis\data\ — install.bat скачает голос там.
echo   Или вручную: scripts\download_voice_deps.ps1 -WhisperModel tiny
echo.
echo Релизный zip: scripts\make_release.bat  (slim: make_release.bat slim)
echo CUDA Whisper: set JARBIS_WHISPER_CUDA=1 ^&^& scripts\setup.bat
pause
