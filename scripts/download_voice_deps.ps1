# download_voice_deps.ps1 — скачивает Piper, Vosk, Whisper ggml для нативного голоса
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$WhisperModel = "small"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Ensure-Dir($path) {
    if (-not (Test-Path $path)) {
        New-Item -ItemType Directory -Path $path -Force | Out-Null
    }
}

function Download-File($url, $dest) {
    if (Test-Path $dest) {
        Write-Host "  уже есть: $dest"
        return
    }
    Write-Host "  скачивание: $url"
    Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing
}

$third = Join-Path $Root "third_party"
$data = Join-Path $Root "data"
Ensure-Dir $third
Ensure-Dir (Join-Path $data "models\whisper")
Ensure-Dir (Join-Path $data "models\vosk")
Ensure-Dir (Join-Path $data "voices\piper")
Ensure-Dir (Join-Path $data "temp")

# --- Piper exe ---
$piperDir = Join-Path $third "piper"
Ensure-Dir $piperDir
$piperZip = Join-Path $third "piper_windows_amd64.zip"
$piperUrl = "https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_windows_amd64.zip"
if (-not (Test-Path (Join-Path $piperDir "piper.exe"))) {
    Download-File $piperUrl $piperZip
    Expand-Archive -Path $piperZip -DestinationPath $piperDir -Force
    $nested = Get-ChildItem -Path $piperDir -Recurse -Filter "piper.exe" | Select-Object -First 1
    if ($nested -and $nested.DirectoryName -ne $piperDir) {
        Copy-Item -Path (Join-Path $nested.DirectoryName "*") -Destination $piperDir -Recurse -Force
    }
    Write-Host "Piper установлен в $piperDir"
}

# --- Vosk DLL ---
$voskDir = Join-Path $third "vosk"
Ensure-Dir $voskDir
$voskZip = Join-Path $third "vosk-win64.zip"
$voskUrl = "https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-win64-0.3.45.zip"
if (-not (Test-Path (Join-Path $voskDir "libvosk.dll"))) {
    Download-File $voskUrl $voskZip
    Expand-Archive -Path $voskZip -DestinationPath $voskDir -Force
    $dll = Get-ChildItem -Path $voskDir -Recurse -Filter "libvosk.dll" | Select-Object -First 1
    if ($dll) {
        Copy-Item $dll.FullName (Join-Path $voskDir "libvosk.dll") -Force
    }
    Write-Host "Vosk DLL в $voskDir"
}

# --- Vosk RU model ---
$voskModelDir = Join-Path $data "models\vosk\vosk-model-small-ru-0.22"
if (-not (Test-Path $voskModelDir)) {
    $voskModelZip = Join-Path $third "vosk-model-small-ru-0.22.zip"
    Download-File "https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip" $voskModelZip
    Expand-Archive -Path $voskModelZip -DestinationPath (Join-Path $data "models\vosk") -Force
    Write-Host "Vosk модель: $voskModelDir"
}

# --- Whisper ggml ---
$ggmlMap = @{
    tiny = "ggml-tiny.bin"
    base = "ggml-base.bin"
    small = "ggml-small.bin"
    medium = "ggml-medium.bin"
    "large-v3" = "ggml-large-v3.bin"
}
$ggmlFile = $ggmlMap[$WhisperModel]
if (-not $ggmlFile) { $ggmlFile = "ggml-small.bin" }
$whisperDest = Join-Path $data "models\whisper\$ggmlFile"
if (-not (Test-Path $whisperDest)) {
    $whisperUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/$ggmlFile"
    Download-File $whisperUrl $whisperDest
    Write-Host "Whisper модель: $whisperDest"
}

# --- Piper RU voice (ruslan) ---
$piperVoice = "ru_RU-ruslan-medium"
$voiceDir = Join-Path $data "voices\piper\$piperVoice"
Ensure-Dir $voiceDir
$onnx = Join-Path $voiceDir "ru_RU-ruslan-medium.onnx"
if (-not (Test-Path $onnx)) {
    $hf = "https://huggingface.co/rhasspy/piper-voices/resolve/main/ru/ru_RU/ruslan/medium"
    Download-File "$hf/ru_RU-ruslan-medium.onnx" $onnx
    Download-File "$hf/ru_RU-ruslan-medium.onnx.json" "$onnx.json"
    Write-Host "Piper голос Руслан скачан"
}

Write-Host ""
Write-Host "Done. Native voice: whisper + piper + vosk"
Write-Host "Set VOICE_BACKEND=auto in .env (native preferred over Python)"
