#pragma once

#include <filesystem>
#include <string>

namespace jarbis::voice::native {

bool piper_available();
bool piper_model_on_disk(const std::string& voice_id);
bool piper_download_model(const std::string& voice_id);

// Озвучить UTF-8 текст через piper.exe (офлайн)
bool piper_speak(const std::string& text, const std::string& voice_id = {});

// Прогрев модели Piper при старте (без озвучки)
bool piper_warmup(const std::string& voice_id = {});

void piper_stop();

std::filesystem::path piper_exe_path();

}  // namespace jarbis::voice::native
