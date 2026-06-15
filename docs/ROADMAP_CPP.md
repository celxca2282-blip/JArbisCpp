# JArbis C++ — план автономного переноса

Цель: полный паритет с Python JArbis, красивый HUD без лагов, нативный голос без обязательного Python.

## Фазы (порядок — не ломать уже работающее)

### Фаза 1 — GUI (гибрид Python + C++)
- [x] **Hybrid HUD:** CustomTkinter UI (Python) + C++ core-server (TCP 17847)
- [x] Win32 HUD отключён по умолчанию (`--win32-gui` только для отладки)
- [x] Запуск: `C:\JArbis\launch_hybrid.bat` или `JArbisC++\ZAPUSTIT.bat`

### Фаза 2 — Голос нативно
- [x] `VOICE_BACKEND=auto` по умолчанию
- [x] openWakeWord: скрыт в GUI до реализации (только Vosk)
- [x] Piper: кэш WAV коротких фраз
- [x] Piper: output_raw в память + прогрев при старте
- [x] Whisper: VAD / таймауты как в Python STT (env → native)
- [ ] Piper in-process (ONNX без spawn)

### Фаза 3 — Команды и паритет логики
- [x] Reserved app patterns, token loop OPEN_APP
- [x] volume_mute через SetMute
- [x] command_registry фразы + LLM hints (основной паритет)
- [x] **cpp.32:** browser_controller (сайты, поиск), window_manager (close/minimize)
- [x] **cpp.32:** session_memory («что ты делал»), command_splitter (составные команды)
- [x] **cpp.32:** LLM теги CLOSE_APP / MINIMIZE_APP
- [x] **cpp.33:** keyboard_controller, mouse_controller
- [x] **cpp.33:** window restore/resize, restore_all_windows
- [x] **cpp.36:** общий `data/` Python↔C++, RPC `run_scenario`, `reload_app_index`, события сценариев
- [x] **cpp.36:** reload STT-профилей (QUALITY/FAST/HARD) в C++ при сохранении настроек
- [ ] bulk окна «все кроме», write_notepad

### Фаза 4 — Тесты и CI
- [x] Тесты: response_parser (+ CLOSE/MINIMIZE)
- [x] Тесты: browser, session_memory, command_splitter, app_resolver, window (32+)
- [ ] CI: сборка с `JARBIS_NATIVE_VOICE=ON` + OFF
- [ ] Smoke: `jarbis --once "время"`

### Фаза 5 — Edge-TTS / онлайн
- [ ] HTTP Edge TTS нативно (или чёткий offline-only режим)
- [ ] Silero опционально

### Фаза 6 — Релиз
- [ ] `make_release.bat slim` + инструкция тестеру
- [ ] Версионирование cpp.N в заголовке и zip

## Правила разработки
1. Каждая фаза — отдельная версия `1.0.0-cpp.N`, сборка + тесты перед следующей.
2. Не трогать `data/` пользователя; общий `.env` с Python сохранять совместимым.
3. GUI: анимация только на отдельном HWND фона, не `InvalidateRect` всей страницы.
4. Python-мост оставлять как fallback (`VOICE_BACKEND=python`).
