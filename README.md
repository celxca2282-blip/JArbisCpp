# JArbis C++ (JArbisCpp)

Нативная Windows-версия голосового ассистента JArbis на C++17.

> **Гибридный режим (рекомендуется):** Python HUD из репозитория [JArbis](https://github.com/celxca2282-blip/JArbis) + этот C++ движок.  
> Клонируйте оба репо **рядом** (`C:\JArbis` + `C:\JArbisC++`), соберите `scripts\setup.bat`, запускайте `C:\JArbis\ZAPUSTIT.bat`.

## v1.0.0-cpp.36

- **Piper** — `--output_raw` в память, PCM-кэш, прогрев при старте (без WAV на диске)
- **command_registry** — фразы/LLM-hints как в Python
- **Микрофон** — hot-swap в настройках + кнопка «Тест»
- **Тесты** — command_registry (+3 → 18)

## v1.0.0-cpp.30

- **Трей** — кастомная cyan-иконка (idle / listening)
- **STT native** — VAD/таймауты из `.env` (как Python)
- **Whisper** — корректный avg logprob (plog токенов)
- **Piper** — кэш коротких фраз, подготовка текста
- **Команды** — reserved app guard, `is_control_action`, true mute
- **LLM** — bare-теги `EXEC:` / `OPEN_APP:` без скобок
- **Тесты** — response_parser (+3 → 15)

## v1.0.0-cpp.29

- **Пузыри диалога** — owner-draw как в Python `conversation_bubble`
- **Плоские combo/listbox** — без белых рамок `WS_EX_CLIENTEDGE`
- **Wake-word** — в GUI только Vosk (native); openWakeWord отложен
- **Настройки** — непрозрачный фон скролла (без артефактов)

## v1.0.0-cpp.28

- **HUD фон** — отдельный слой под контролами; анимация сканлайна только на «Обзор» (без лагов)
- **Навигация** — owner-draw как в Python
- **План переноса:** `docs/ROADMAP_CPP.md`

- **Очистить ленту** — сбрасывает и GUI, и буфер движка
- **Slim-релиз** — `make_release.bat slim` без `third_party` (~15 МБ меньше)
- **Версия** в заголовке окна и на странице настроек
- **setup.bat** — `set JARBIS_WHISPER_CUDA=1` перед сборкой для GPU Whisper
- **cpp.24** — SAPI TTS нативно, Whisper CUDA опция
- **cpp.21** — VOICE_BACKEND, Edge-предупреждения, статус Whisper, CI
- **cpp.20** — релизный zip, поиск ярлыков

## Быстрый старт

```powershell
cd C:\JArbisC++
.\scripts\setup.bat
.\ZAPUSTIT.bat
```

Тесты: `.\build\tests\Release\jarbis_tests.exe`  
Релиз: `.\scripts\make_release.bat` (полный) или `.\scripts\make_release.bat slim`

## Голос

| VOICE_BACKEND | Поведение |
|---------------|-----------|
| `auto` | Native если модели есть, иначе Python |
| `native` | Piper офлайн / Windows SAPI |
| `python` | Edge-TTS, SAPI |

```powershell
.\scripts\download_voice_deps.ps1
```

## Дорожная карта

| Этап | Статус |
|------|--------|
| Ядро + native + GUI polish | ✅ |
| Edge-TTS нативно | 🔜 |
| Qt GUI | 🔜 |
