# make_release_zip.ps1 - JArbis C++ release archive for testers
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$Version = "",
    [string]$Config = "Release",
    [switch]$Slim
)

$ErrorActionPreference = "Stop"
Set-Location $Root

$exe = Join-Path $Root "build\$Config\jarbis.exe"
if (-not (Test-Path $exe)) {
    Write-Error "Build not found: $exe - run scripts\setup.bat first"
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $Version = "1.0.0-cpp.25"
    $cfgH = Join-Path $Root "include\jarbis\config.hpp"
    if (Test-Path $cfgH) {
        $line = Select-String -Path $cfgH -Pattern 'version = "' | Select-Object -First 1
        if ($line -and $line.Line -match 'version = "([^"]+)"') {
            $Version = $Matches[1]
        }
    }
}

$stamp = Get-Date -Format "yyyyMMdd"
$suffix = if ($Slim) { "slim" } else { "full" }
$zipName = "JArbisCpp-$Version-win64-$suffix-$stamp.zip"
$stage = Join-Path $Root "dist\stage"
$outDir = Join-Path $stage "JArbisCpp"
$zipPath = Join-Path $Root "dist\$zipName"

if (Test-Path $stage) {
    Remove-Item $stage -Recurse -Force
}
New-Item -ItemType Directory -Path $outDir -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $outDir "data\temp") -Force | Out-Null

Copy-Item $exe (Join-Path $outDir "jarbis.exe")

$scriptsDst = Join-Path $outDir "scripts"
if (Test-Path (Join-Path $Root "scripts")) {
    Copy-Item (Join-Path $Root "scripts") $scriptsDst -Recurse -Force
}

$tpSrc = Join-Path $Root "third_party"
if (-not $Slim -and (Test-Path $tpSrc)) {
    Copy-Item $tpSrc (Join-Path $outDir "third_party") -Recurse -Force
} elseif ($Slim) {
    $tpNote = Join-Path $outDir "third_party"
    New-Item -ItemType Directory -Path $tpNote -Force | Out-Null
    $noteText = @"
Slim release: Piper/Vosk not included (~15 MB smaller).
Run after unpack:
  powershell -ExecutionPolicy Bypass -File scripts\download_voice_deps.ps1
"@
    Set-Content -Path (Join-Path $tpNote "README_SLIM.txt") -Value $noteText -Encoding UTF8
}

foreach ($f in @("README.md", ".env.example", "ZAPUSTIT.bat")) {
    $src = Join-Path $Root $f
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $outDir $f)
    }
}

$dataDst = Join-Path $outDir "data"
foreach ($name in @("scenarios.json", "gui_settings.json")) {
    $src = Join-Path $Root "data\$name"
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $dataDst $name)
    } elseif ($name -eq "scenarios.json" -and (Test-Path "C:\JArbis\data\scenarios.json")) {
        Copy-Item "C:\JArbis\data\scenarios.json" (Join-Path $dataDst $name)
    }
}

$voiceHint = if ($Slim) {
    "Slim build: run scripts\download_voice_deps.ps1 for Piper/Vosk/Whisper."
} else {
    "Offline voice: scripts\download_voice_deps.ps1 (if models missing)."
}

$readmeRu = @"
JArbis C++ $Version ($suffix)

1. Unpack to a folder (ASCII path recommended).
2. Copy .env.example to .env and set OPENAI_API_KEY for LLM.
3. Run ZAPUSTIT.bat or jarbis.exe

$voiceHint

CUDA Whisper (optional): rebuild with -DJARBIS_WHISPER_CUDA=ON

Text-only: DEBUG_TEXT_MODE=true in .env
"@
Set-Content -Path (Join-Path $outDir "README_RU.txt") -Value $readmeRu -Encoding UTF8

New-Item -ItemType Directory -Path (Join-Path $Root "dist") -Force | Out-Null
if (Test-Path $zipPath) {
    Remove-Item $zipPath -Force
}
Compress-Archive -Path $outDir -DestinationPath $zipPath -CompressionLevel Optimal

$sizeMb = [math]::Round((Get-Item $zipPath).Length / 1MB, 1)
Write-Host "Release ($suffix): $zipPath ($sizeMb MB)" -ForegroundColor Green
