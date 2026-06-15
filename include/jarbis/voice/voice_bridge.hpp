#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace jarbis::voice {

// Голосовой мост: вызывает Python JArbis (STT/TTS/Vosk), если найден C:\JArbis
struct VoiceResult {
    std::string text;
    bool ok = false;
    std::optional<float> logprob;
};

using LevelCallback = std::function<void(float)>;

bool is_voice_available();

// Ожидание wake word + одна фраза STT (on_level — уровень с микрофона 0..1)
std::optional<VoiceResult> listen_once(LevelCallback on_level = nullptr);

// Короткий тест микрофона без wake word (~4 сек)
std::optional<VoiceResult> mic_test(LevelCallback on_level = nullptr);

// Озвучить текст через Python TTS
bool speak(const std::string& text);

// Прервать текущую озвучку (нативный Piper / WinMM)
void stop_speech();

struct MicDevice {
    std::string id;
    std::string label;
};

// Список микрофонов из Python STT (пусто, если мост недоступен)
std::vector<MicDevice> list_input_devices();

// Пресет голоса из Python VOICE_PRESETS
struct VoicePreset {
    std::string id;
    std::string label;
    std::string engine;
    std::string piper_voice;
    std::string tts_voice;
    std::string tts_rate;
    std::string tts_pitch;
    bool offline = false;
    bool downloaded = false;
};

// Каталог голосов (Piper + Edge + SAPI)
std::vector<VoicePreset> list_voice_presets();

// Превью выбранного пресета
bool preview_voice_preset(const std::string& preset_id);

// Скачать Piper-модель (~50 МБ)
bool download_piper_voice(const std::string& piper_voice_id);

// Перезагрузить STT/TTS после сохранения настроек
bool reload_voice_runtime();

// Текущий бэкенд: native / python / unavailable
std::string active_backend_label();

// Активен ли нативный стек (не Python-мост)
bool uses_native_voice();

// Статус файла модели Whisper на диске
std::string whisper_model_status_text();

}  // namespace jarbis::voice

#include "jarbis/voice/voice_preset_utils.hpp"
