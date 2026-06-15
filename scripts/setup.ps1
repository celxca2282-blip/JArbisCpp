# Первичная настройка JArbis C++
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path | Split-Path -Parent
Set-Location $Root

Write-Host "JArbis C++ setup..." -ForegroundColor Cyan

if (-not (Test-Path ".env")) {
    if (Test-Path "C:\JArbis\.env") {
        Copy-Item "C:\JArbis\.env" ".env"
        Write-Host "Скопирован .env из C:\JArbis"
    } else {
        Copy-Item ".env.example" ".env"
        Write-Host "Создан .env из примера — добавьте OPENAI_API_KEY"
    }
}

if (-not (Test-Path "data\scenarios.json")) {
    if (Test-Path "C:\JArbis\data\scenarios.json") {
        Copy-Item "C:\JArbis\data\scenarios.json" "data\scenarios.json"
        Write-Host "Скопирован scenarios.json"
    }
}

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) {
    Write-Host "CMake не найден. Установите: https://cmake.org/download/" -ForegroundColor Red
    exit 1
}

cmake -B build -G "Visual Studio 17 2022" -A x64
if ($LASTEXITCODE -ne 0) {
    Write-Host "Попробуйте: cmake -B build" -ForegroundColor Yellow
    cmake -B build
}

cmake --build build --config Release
Write-Host ""
Write-Host "Готово: .\build\Release\jarbis.exe" -ForegroundColor Green
