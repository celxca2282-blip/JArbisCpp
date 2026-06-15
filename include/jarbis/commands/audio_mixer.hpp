#pragma once

#include <optional>
#include <string>
#include <vector>

namespace jarbis::commands {

struct OutputDevice {
    std::string id;
    std::string label;
};

// Парсит голосовую команду звуковой матрицы; id для execute_audio_command
std::optional<std::string> parse_local_audio_command(const std::string& text);

// Выполняет команду (app_volume_discord_40, list_audio_sessions и t.д.)
std::string execute_audio_command(const std::string& command_id);

std::vector<OutputDevice> list_output_devices();
bool set_default_output_device(const std::string& device_id);

// Системный mute (как Python volume_mute)
bool set_master_mute(bool mute);

}  // namespace jarbis::commands
