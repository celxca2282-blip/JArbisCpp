# download_voice_deps.ps1 - Piper, Vosk, Whisper ggml for native voice
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$WhisperModel = "small",
    [switch]$Force,
    # Только Piper exe + Vosk DLL (~40 МБ). Без Whisper/Vosk-модели/голоса.
    [switch]$EssentialsOnly
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Ensure-Dir($path) {
    if (-not (Test-Path $path)) {
        New-Item -ItemType Directory -Path $path -Force | Out-Null
    }
}

# Validates zip (broken downloads are often small HTML error pages)
function Test-ValidZip($path) {
    if (-not (Test-Path $path)) { return $false }
    try {
        Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
        $zip = [System.IO.Compression.ZipFile]::OpenRead($path)
        $ok = $zip.Entries.Count -gt 0
        $zip.Dispose()
        return $ok
    } catch {
        return $false
    }
}

function Download-File($url, $dest, [long]$MinBytes = 1024) {
    $need = $Force.IsPresent
    if (Test-Path $dest) {
        $len = (Get-Item $dest).Length
        if ($len -lt $MinBytes) {
            Write-Host "  corrupt file ($len bytes), re-download: $dest"
            Remove-Item $dest -Force
            $need = $true
        } elseif ($dest -like "*.zip" -and -not (Test-ValidZip $dest)) {
            Write-Host "  corrupt zip, re-download: $dest"
            Remove-Item $dest -Force
            $need = $true
        } else {
            Write-Host "  ok: $dest ($len bytes)"
            return
        }
    } else {
        $need = $true
    }
    if (-not $need) { return }

    Write-Host "  download: $url"
    $tmp = "$dest.download"
    if (Test-Path $tmp) { Remove-Item $tmp -Force }

    $maxRetries = 3
    $lastErr = $null
    for ($i = 1; $i -le $maxRetries; $i++) {
        try {
            if (Get-Command curl.exe -ErrorAction SilentlyContinue) {
                & curl.exe -L --retry 3 --connect-timeout 60 --max-time 7200 -o $tmp $url
                if ($LASTEXITCODE -ne 0) { throw "curl exit $LASTEXITCODE" }
            } else {
                Invoke-WebRequest -Uri $url -OutFile $tmp -UseBasicParsing -TimeoutSec 7200
            }
            $lastErr = $null
            break
        } catch {
            $lastErr = $_
            if (Test-Path $tmp) { Remove-Item $tmp -Force -ErrorAction SilentlyContinue }
            if ($i -lt $maxRetries) {
                Write-Host "  retry $i/$maxRetries..."
                Start-Sleep -Seconds 5
            }
        }
    }
    if ($lastErr) { throw $lastErr }
    if (-not (Test-Path $tmp)) { throw "Download failed: $url" }
    $got = (Get-Item $tmp).Length
    if ($got -lt $MinBytes) {
        Remove-Item $tmp -Force -ErrorAction SilentlyContinue
        throw "Download too small ($got bytes): $url"
    }
    if ($dest -like "*.zip" -and -not (Test-ValidZip $tmp)) {
        Remove-Item $tmp -Force -ErrorAction SilentlyContinue
        throw "Downloaded zip is corrupt: $url"
    }
    Move-Item -Path $tmp -Destination $dest -Force
    Write-Host "  saved: $dest ($got bytes)"
}

$third = Join-Path $Root "third_party"
$data = Join-Path $Root "data"
Ensure-Dir $third
Ensure-Dir (Join-Path $data "models\whisper")
Ensure-Dir (Join-Path $data "models\vosk")
Ensure-Dir (Join-Path $data "voices\piper")
Ensure-Dir (Join-Path $data "temp")

Write-Host "Native voice deps (whisper + piper + vosk)..."

# --- Piper exe ---
$piperDir = Join-Path $third "piper"
Ensure-Dir $piperDir
$piperZip = Join-Path $third "piper_windows_amd64.zip"
$piperUrl = "https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_windows_amd64.zip"
if (-not (Test-Path (Join-Path $piperDir "piper.exe"))) {
    Download-File $piperUrl $piperZip -MinBytes 1000000
    Expand-Archive -Path $piperZip -DestinationPath $piperDir -Force
    $nested = Get-ChildItem -Path $piperDir -Recurse -Filter "piper.exe" | Select-Object -First 1
    if ($nested -and $nested.DirectoryName -ne $piperDir) {
        Copy-Item -Path (Join-Path $nested.DirectoryName "*") -Destination $piperDir -Recurse -Force
    }
    Write-Host "Piper: $piperDir"
}

# --- Vosk DLL ---
$voskDir = Join-Path $third "vosk"
Ensure-Dir $voskDir
$voskZip = Join-Path $third "vosk-win64.zip"
$voskUrl = "https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-win64-0.3.45.zip"
if (-not (Test-Path (Join-Path $voskDir "libvosk.dll"))) {
    Download-File $voskUrl $voskZip -MinBytes 1000000
    Expand-Archive -Path $voskZip -DestinationPath $voskDir -Force
    $dll = Get-ChildItem -Path $voskDir -Recurse -Filter "libvosk.dll" | Select-Object -First 1
    if ($dll) {
        Copy-Item $dll.FullName (Join-Path $voskDir "libvosk.dll") -Force
    }
    Write-Host "Vosk DLL: $voskDir"
}

# --- Vosk RU model (~45 MB) ---
$voskModelDir = Join-Path $data "models\vosk\vosk-model-small-ru-0.22"
if (-not $EssentialsOnly -and -not (Test-Path $voskModelDir)) {
    $voskModelZip = Join-Path $third "vosk-model-small-ru-0.22.zip"
    $voskModelUrl = "https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip"
    Download-File $voskModelUrl $voskModelZip -MinBytes 40000000
    Expand-Archive -Path $voskModelZip -DestinationPath (Join-Path $data "models\vosk") -Force
    Write-Host "Vosk model: $voskModelDir"
}

# --- Whisper ggml ---
$ggmlMap = @{
    tiny       = "ggml-tiny.bin"
    base       = "ggml-base.bin"
    small      = "ggml-small.bin"
    medium     = "ggml-medium.bin"
    "large-v3" = "ggml-large-v3.bin"
}
$ggmlFile = $ggmlMap[$WhisperModel]
if (-not $ggmlFile) { $ggmlFile = "ggml-small.bin" }
$whisperDest = Join-Path $data "models\whisper\$ggmlFile"
$whisperMin = @{
    "ggml-tiny.bin"     = 70000000
    "ggml-base.bin"     = 140000000
    "ggml-small.bin"    = 460000000
    "ggml-medium.bin"   = 1500000000
    "ggml-large-v3.bin" = 2900000000
}
$wMin = 50000000
if ($whisperMin.ContainsKey($ggmlFile)) { $wMin = $whisperMin[$ggmlFile] }
if (-not $EssentialsOnly -and -not (Test-Path $whisperDest)) {
    $whisperUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/$ggmlFile"
    Download-File $whisperUrl $whisperDest -MinBytes $wMin
    Write-Host "Whisper: $whisperDest"
}

# --- Piper RU voice (ruslan) ---
$piperVoice = "ru_RU-ruslan-medium"
$voiceDir = Join-Path $data "voices\piper\$piperVoice"
Ensure-Dir $voiceDir
$onnx = Join-Path $voiceDir "ru_RU-ruslan-medium.onnx"
if (-not $EssentialsOnly -and -not (Test-Path $onnx)) {
    $hf = "https://huggingface.co/rhasspy/piper-voices/resolve/main/ru/ru_RU/ruslan/medium"
    Download-File "$hf/ru_RU-ruslan-medium.onnx" $onnx -MinBytes 1000000
    Download-File "$hf/ru_RU-ruslan-medium.onnx.json" "$onnx.json" -MinBytes 100
    Write-Host "Piper voice ruslan downloaded"
}

Write-Host ""
if ($EssentialsOnly) {
    Write-Host "Essentials OK (piper + vosk dll). Heavy models skipped."
    Write-Host "Full voice later: scripts\download_voice_deps.ps1 -WhisperModel tiny"
    Write-Host "Or use Python data/ via JARBIS_PYTHON_ROOT (hybrid mode)."
} else {
    Write-Host "Done. Native voice: whisper + piper + vosk"
}
