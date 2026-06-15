#pragma once

#include <optional>
#include <string>
#include <vector>

namespace jarbis::commands {

struct AppEntry {
    std::string display_name;
    std::string normalized_name;
    std::string launch_path;
    std::string source;
};

// Загрузка data/apps_index.json (или из Python JArbis)
std::vector<AppEntry> load_app_index();

// Загружает кэш или пересканирует Пуск (как Python load_or_build_index)
std::vector<AppEntry> load_or_build_index(bool force_rescan = false);

struct FindResult {
    std::optional<AppEntry> entry;
    bool ambiguous = false;
};

FindResult find_app(const std::string& query, float min_score = -1.0f);

bool matches_known_app_alias(const std::string& text);

// Сканирует меню «Пуск» (+ UWP через PowerShell) и сохраняет apps_index.json
std::vector<AppEntry> build_app_index(bool include_uwp = true);
bool save_app_index(const std::vector<AppEntry>& entries);

// Удаляет файл индекса приложений
std::pair<bool, std::string> delete_app_index();

struct LaunchAppResult {
    std::optional<std::string> message;
    bool ambiguous = false;
};

std::string normalize_app_query(const std::string& query);
std::vector<std::string> extract_app_tokens(const std::string& query, const std::string& original_query = {});
LaunchAppResult resolve_and_launch_app(const std::string& query, const std::string& original_query = {});

std::string launch_app(const AppEntry& entry);

// Имена приложений для initial_prompt Whisper
std::vector<std::string> get_top_app_names_for_prompt(int limit = 24);

}  // namespace jarbis::commands
