#pragma once

#include <string>
#include <vector>

namespace jarbis::commands {

// Найденная игра для импорта в user_apps
struct GameCandidate {
    std::string display_name;
    std::string exe_path;
    std::string source;  // steam | epic | folder_scan
};

// Сканирует Steam, Epic и типичные папки Games
std::vector<GameCandidate> scan_games();

}  // namespace jarbis::commands
