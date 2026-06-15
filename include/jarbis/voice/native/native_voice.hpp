#pragma once

#include "jarbis/voice/voice_bridge.hpp"

namespace jarbis::voice::native {

// Нативный офлайн-голос: whisper.cpp + vosk + piper.exe
bool is_available();
bool init();
void shutdown();

std::optional<VoiceResult> listen_once(LevelCallback on_level = nullptr);
std::optional<VoiceResult> mic_test(LevelCallback on_level = nullptr);
bool speak(const std::string& text);

std::vector<MicDevice> list_input_devices();
std::vector<VoicePreset> list_voice_presets();
bool preview_voice_preset(const std::string& preset_id);
bool download_piper_voice(const std::string& piper_voice_id);
bool reload_runtime();

std::string backend_label();

}  // namespace jarbis::voice::native
