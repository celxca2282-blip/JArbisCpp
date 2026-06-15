#pragma once

#include <string>

namespace jarbis::win {

// Запуск URI / exe / shell:AppsFolder
bool shell_open(const std::wstring& target);
bool open_url(const std::string& url);
bool open_settings(const std::string& settings_id);
bool open_explorer();
bool open_notepad();
bool open_calculator();
bool open_cmd();
bool open_task_manager();
bool open_browser();
bool open_paint();
bool set_master_volume_percent(int percent);

}  // namespace jarbis::win
