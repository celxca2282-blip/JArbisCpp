#include "jarbis/commands/game_scanner.hpp"

#include <optional>

#include "jarbis/util/logger.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>

namespace jarbis::commands {

namespace {

const std::vector<std::filesystem::path> kCommonGameDirs = {
    std::filesystem::path(R"(C:\Games)"),
    std::filesystem::path(R"(D:\Games)"),
    std::filesystem::path(R"(E:\Games)"),
    std::filesystem::path(R"(C:\Program Files (x86)\Steam\steamapps\common)"),
    std::filesystem::path(R"(D:\SteamLibrary\steamapps\common)"),
};

const std::set<std::string> kSkipExe = {
    "uninstall.exe", "setup.exe", "launcher.exe", "redist.exe", "crashhandler.exe",
};

bool is_skip_exe(const std::string& name) {
    const auto lower = name;
    return kSkipExe.count(lower) > 0;
}

// Парсит пути библиотек Steam из libraryfolders.vdf
std::vector<std::filesystem::path> parse_steam_library_paths(const std::filesystem::path& vdf_path) {
    std::vector<std::filesystem::path> paths;
    try {
        if (!std::filesystem::is_regular_file(vdf_path)) {
            return paths;
        }
        std::ifstream in(vdf_path);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto steam_root = vdf_path.parent_path().parent_path();
        paths.push_back(steam_root / "common");

        std::regex re(R"re("path"\s+"([^"]+)")re");
        for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) {
            auto raw = (*it)[1].str();
            const std::string backslash = "\\";
            raw = std::regex_replace(raw, std::regex("\\\\\\\\"), backslash);
            const auto common = std::filesystem::path(raw) / "steamapps" / "common";
            if (std::filesystem::is_directory(common)) {
                paths.push_back(common);
            }
        }
    } catch (const std::exception& e) {
        JLOG_WARN("Ошибка чтения Steam VDF: %s", e.what());
    }
    return paths;
}

// Ищет главный .exe в папке игры
std::optional<std::filesystem::path> find_main_exe(const std::filesystem::path& game_dir) {
    try {
        std::vector<std::filesystem::path> exes;
        for (const auto& entry : std::filesystem::directory_iterator(game_dir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".exe" &&
                !is_skip_exe(entry.path().filename().string())) {
                exes.push_back(entry.path());
            }
        }
        if (exes.empty()) {
            for (const auto& sub : std::filesystem::directory_iterator(game_dir)) {
                if (!sub.is_directory()) {
                    continue;
                }
                for (const auto& entry : std::filesystem::directory_iterator(sub.path())) {
                    if (entry.is_regular_file() && entry.path().extension() == ".exe" &&
                        !is_skip_exe(entry.path().filename().string())) {
                        exes.push_back(entry.path());
                    }
                }
            }
        }
        if (exes.empty()) {
            return std::nullopt;
        }
        const auto dir_name = game_dir.filename().string();
        for (const auto& exe : exes) {
            const auto stem = exe.stem().string();
            std::string lower_stem = stem;
            std::transform(lower_stem.begin(), lower_stem.end(), lower_stem.begin(), ::tolower);
            std::string lower_dir = dir_name;
            std::transform(lower_dir.begin(), lower_dir.end(), lower_dir.begin(), ::tolower);
            if (lower_stem.find(lower_dir) != std::string::npos) {
                return exe;
            }
        }
        return exes.front();
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<GameCandidate> scan_steam() {
    std::vector<GameCandidate> found;
    const char* pf86 = std::getenv("ProgramFiles(x86)");
    const std::filesystem::path vdf = (pf86 ? std::filesystem::path(pf86) : std::filesystem::path(R"(C:\Program Files (x86)")) /
                                      "Steam" / "steamapps" / "libraryfolders.vdf";
    for (const auto& common_dir : parse_steam_library_paths(vdf)) {
        if (!std::filesystem::is_directory(common_dir)) {
            continue;
        }
        try {
            for (const auto& game_dir : std::filesystem::directory_iterator(common_dir)) {
                if (!game_dir.is_directory()) {
                    continue;
                }
                const auto exe = find_main_exe(game_dir.path());
                if (exe) {
                    found.push_back({game_dir.path().filename().string(),
                                     std::filesystem::absolute(*exe).string(), "steam"});
                }
            }
        } catch (const std::exception& e) {
            JLOG_WARN("Ошибка сканирования %s: %s", common_dir.string().c_str(), e.what());
        }
    }
    return found;
}

std::vector<GameCandidate> scan_epic() {
    std::vector<GameCandidate> found;
    const char* program_data = std::getenv("ProgramData");
    const std::filesystem::path manifests =
        (program_data ? std::filesystem::path(program_data) : std::filesystem::path(R"(C:\ProgramData)")) /
        "Epic" / "EpicGamesLauncher" / "Data" / "Manifests";
    if (!std::filesystem::is_directory(manifests)) {
        return found;
    }
    try {
        for (const auto& manifest_file : std::filesystem::directory_iterator(manifests)) {
            if (manifest_file.path().extension() != ".item") {
                continue;
            }
            try {
                std::ifstream in(manifest_file.path());
                nlohmann::json data;
                in >> data;
                const std::string install_dir = data.value("InstallLocation", "");
                const std::string launch_exe = data.value("LaunchExecutable", "");
                std::string display = data.value("DisplayName", "");
                if (display.empty()) {
                    display = data.value("AppName", manifest_file.path().stem().string());
                }
                if (install_dir.empty() || launch_exe.empty()) {
                    continue;
                }
                const auto exe_path = std::filesystem::path(install_dir) / launch_exe;
                if (std::filesystem::is_regular_file(exe_path)) {
                    found.push_back(
                        {display, std::filesystem::absolute(exe_path).string(), "epic"});
                }
            } catch (...) {
                continue;
            }
        }
    } catch (const std::exception& e) {
        JLOG_WARN("Ошибка сканирования Epic: %s", e.what());
    }
    return found;
}

std::vector<GameCandidate> scan_game_folders() {
    std::vector<GameCandidate> found;
    for (const auto& base : kCommonGameDirs) {
        if (!std::filesystem::is_directory(base)) {
            continue;
        }
        try {
            for (const auto& item : std::filesystem::directory_iterator(base)) {
                if (!item.is_directory()) {
                    continue;
                }
                const auto exe = find_main_exe(item.path());
                if (exe) {
                    found.push_back(
                        {item.path().filename().string(), std::filesystem::absolute(*exe).string(),
                         "folder_scan"});
                }
            }
        } catch (const std::exception& e) {
            JLOG_WARN("Ошибка сканирования %s: %s", base.string().c_str(), e.what());
        }
    }
    return found;
}

std::vector<GameCandidate> dedupe(std::vector<GameCandidate> candidates) {
    std::set<std::string> seen;
    std::vector<GameCandidate> result;
    for (auto& item : candidates) {
        std::string key = item.exe_path;
        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
        if (seen.count(key)) {
            continue;
        }
        seen.insert(key);
        result.push_back(std::move(item));
    }
    std::sort(result.begin(), result.end(),
              [](const GameCandidate& a, const GameCandidate& b) {
                  std::string na = a.display_name;
                  std::string nb = b.display_name;
                  std::transform(na.begin(), na.end(), na.begin(), ::tolower);
                  std::transform(nb.begin(), nb.end(), nb.begin(), ::tolower);
                  return na < nb;
              });
    return result;
}

}  // namespace

std::vector<GameCandidate> scan_games() {
    try {
        std::vector<GameCandidate> all;
        auto steam = scan_steam();
        all.insert(all.end(), steam.begin(), steam.end());
        auto epic = scan_epic();
        all.insert(all.end(), epic.begin(), epic.end());
        auto folders = scan_game_folders();
        all.insert(all.end(), folders.begin(), folders.end());
        const auto result = dedupe(std::move(all));
        JLOG_INFO("Скан игр: найдено %zu кандидатов", result.size());
        return result;
    } catch (const std::exception& e) {
        JLOG_ERROR("scan_games: %s", e.what());
        return {};
    }
}

}  // namespace jarbis::commands
