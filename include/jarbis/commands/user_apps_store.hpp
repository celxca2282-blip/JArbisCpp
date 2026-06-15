#pragma once

#include "jarbis/commands/game_scanner.hpp"

#include <optional>
#include <string>
#include <vector>

namespace jarbis::commands {

struct UserApp {
    std::string id;
    std::string display_name;
    std::string action_type;  // exe | url | folder
    std::string exe_path;
    std::string working_dir;
    std::string args;
    std::string url;
    std::string folder_path;
    std::vector<std::string> voice_triggers;
    bool enabled = true;
    std::string source = "manual";
};

std::vector<UserApp> load_user_apps();
bool save_user_apps(const std::vector<UserApp>& apps);

// Добавляет ярлык; возвращает ошибку или пустую строку при успехе
std::pair<std::optional<UserApp>, std::string> add_shortcut(
    const std::string& display_name,
    const std::string& action_type,
    const std::vector<std::string>& voice_triggers,
    const std::string& exe_path = "",
    const std::string& url = "",
    const std::string& folder_path = "",
    const std::string& source = "manual");

bool delete_user_app(const std::string& app_id);
int count_manual_apps();
int count_scanned_apps();
int delete_manual_apps();
int delete_scanned_apps();
int import_game_candidates(const std::vector<struct GameCandidate>& candidates);

std::optional<UserApp> find_user_app_by_voice(const std::string& text);
std::optional<UserApp> get_user_app_by_id(const std::string& id);
std::string launch_user_app(const UserApp& app);

}  // namespace jarbis::commands
