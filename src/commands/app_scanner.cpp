#include "jarbis/commands/app_scanner.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/win_exec.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <windows.h>

namespace jarbis::commands {

namespace {

float ratio_similarity(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) {
        return 0.0f;
    }
    size_t matches = 0;
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        if (a[i] == b[i]) {
            ++matches;
        }
    }
    return static_cast<float>(matches) / static_cast<float>(std::max(a.size(), b.size()));
}

// Исправленный fuzzy: короткие слова (<3) не считаются частичным совпадением
float score_match(const std::string& query, const AppEntry& entry) {
    const auto& name = entry.normalized_name;
    if (query == name) {
        return 1.0f;
    }

    const auto q_words = strutil::split_words(query);
    const auto n_words = strutil::split_words(name);
    if (q_words.size() >= 2) {
        int matched = 0;
        for (const auto& w : q_words) {
            if (std::find(n_words.begin(), n_words.end(), w) != n_words.end()) {
                ++matched;
                continue;
            }
            bool partial = false;
            for (const auto& nw : n_words) {
                if (nw.size() < 3 || w.size() < 3) {
                    continue;
                }
                if (w.find(nw) != std::string::npos || nw.find(w) != std::string::npos) {
                    partial = true;
                    break;
                }
            }
            if (partial) {
                ++matched;
            }
        }
        const float overlap = static_cast<float>(matched) / static_cast<float>(q_words.size());
        const float ratio = ratio_similarity(query, name);
        if (overlap < 0.5f) {
            return ratio * 0.4f;
        }
        if (overlap < 1.0f) {
            return overlap * 0.75f + ratio * 0.15f;
        }
        return 0.88f + std::min(0.12f, overlap * 0.12f);
    }

    if (query.size() >= 3 && name.find(query) != std::string::npos) {
        return 0.85f + 0.1f * (static_cast<float>(query.size()) / static_cast<float>(name.size()));
    }
    return ratio_similarity(query, name);
}

float threshold_for(const std::string& query) {
    const auto words = strutil::split_words(query);
    if (words.size() >= 2) {
        return config().app_fuzzy_min_score_multiword;
    }
    return config().app_fuzzy_min_score;
}

std::string normalize_app_name(const std::string& name) {
    auto s = strutil::replace_yo(strutil::to_lower(name));
    for (char& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c)) {
            ch = ' ';
        }
    }
    s = std::regex_replace(s, std::regex(R"(\s+)"), " ");
    return strutil::trim(s);
}

bool is_blacklisted(const std::string& display_name, const std::string& normalized) {
    if (normalized.empty()) {
        return true;
    }
    static const char* blacklist[] = {"cmd", "powershell", "pwsh", "regedit", "mmc", "taskkill"};
    for (const auto* b : blacklist) {
        if (normalized == b) {
            return true;
        }
    }
    static const char* skip_parts[] = {"uninstall", "удалить", "documentation", "readme"};
    const auto lower = strutil::to_lower(display_name);
    for (const auto* p : skip_parts) {
        if (lower.find(p) != std::string::npos || normalized.find(p) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool should_skip_shortcut(const std::string& filename) {
    std::string stem = filename;
    if (stem.size() > 4 && strutil::to_lower(stem).substr(stem.size() - 4) == ".lnk") {
        stem = stem.substr(0, stem.size() - 4);
    }
    if (stem.empty()) {
        return true;
    }
    const auto lower = strutil::to_lower(stem);
    if (lower.rfind("uninstall", 0) == 0) {
        return true;
    }
    return false;
}

std::vector<std::filesystem::path> start_menu_dirs() {
    std::vector<std::filesystem::path> dirs;
    if (const char* program_data = std::getenv("ProgramData")) {
        dirs.push_back(std::filesystem::path(program_data) / "Microsoft/Windows/Start Menu/Programs");
    } else {
        dirs.push_back(R"(C:\ProgramData\Microsoft\Windows\Start Menu\Programs)");
    }
    if (const char* appdata = std::getenv("APPDATA")) {
        dirs.push_back(std::filesystem::path(appdata) / "Microsoft/Windows/Start Menu/Programs");
    }
    return dirs;
}

std::string run_powershell_capture(const std::wstring& script) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        return {};
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command " + script;
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                      &pi)) {
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return {};
    }
    CloseHandle(write_pipe);
    std::string output;
    char buf[4096];
    DWORD read = 0;
    while (ReadFile(read_pipe, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
        buf[read] = '\0';
        output += buf;
    }
    WaitForSingleObject(pi.hProcess, 60000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(read_pipe);
    return output;
}

std::vector<AppEntry> scan_start_menu() {
    std::map<std::string, AppEntry> seen;
    for (const auto& start_dir : start_menu_dirs()) {
        if (!std::filesystem::is_directory(start_dir)) {
            continue;
        }
        try {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(start_dir)) {
                if (!entry.is_regular_file()) {
                    continue;
                }
                const auto fname = entry.path().filename().string();
                if (fname.size() < 5 || strutil::to_lower(fname).substr(fname.size() - 4) != ".lnk") {
                    continue;
                }
                if (should_skip_shortcut(fname)) {
                    continue;
                }
                const std::string display = entry.path().stem().string();
                const std::string norm = normalize_app_name(display);
                if (is_blacklisted(display, norm)) {
                    continue;
                }
                AppEntry app;
                app.display_name = display;
                app.normalized_name = norm;
                app.launch_path = std::filesystem::absolute(entry.path()).string();
                app.source = "start_menu";
                const auto it = seen.find(norm);
                if (it == seen.end() || app.launch_path.size() < it->second.launch_path.size()) {
                    seen[norm] = app;
                }
            }
        } catch (const std::exception& e) {
            JLOG_WARN("scan %s: %s", start_dir.string().c_str(), e.what());
        }
    }
    std::vector<AppEntry> out;
    for (const auto& [_, e] : seen) {
        out.push_back(e);
    }
    return out;
}

std::vector<AppEntry> scan_uwp_apps() {
    std::vector<AppEntry> entries;
    const std::wstring ps =
        L"\"[Console]::OutputEncoding=[Text.UTF8Encoding]::UTF8; "
        L"Get-StartApps | Where-Object { $_.Name -ne '' } | "
        L"Select-Object Name,AppID | ConvertTo-Json -Compress\"";
    const std::string raw = run_powershell_capture(ps);
    if (raw.empty()) {
        return entries;
    }
    try {
        auto parsed = nlohmann::json::parse(raw);
        if (parsed.is_object()) {
            parsed = nlohmann::json::array({parsed});
        }
        for (const auto& item : parsed) {
            const std::string display = item.value("Name", "");
            const std::string app_id = item.value("AppID", "");
            if (display.empty() || app_id.empty()) {
                continue;
            }
            const std::string norm = normalize_app_name(display);
            if (is_blacklisted(display, norm)) {
                continue;
            }
            AppEntry e;
            e.display_name = display;
            e.normalized_name = norm;
            e.launch_path = "shell:AppsFolder\\" + app_id;
            e.source = "uwp";
            entries.push_back(std::move(e));
        }
    } catch (const std::exception& e) {
        JLOG_WARN("UWP scan parse: %s", e.what());
    }
    return entries;
}

std::vector<AppEntry> merge_entries(const std::vector<AppEntry>& a, const std::vector<AppEntry>& b) {
    std::map<std::string, AppEntry> seen;
    auto ingest = [&](const std::vector<AppEntry>& src) {
        for (const auto& entry : src) {
            const auto it = seen.find(entry.normalized_name);
            if (it == seen.end() || entry.launch_path.size() < it->second.launch_path.size()) {
                seen[entry.normalized_name] = entry;
            }
        }
    };
    ingest(a);
    ingest(b);
    std::vector<AppEntry> out;
    for (const auto& [_, e] : seen) {
        out.push_back(e);
    }
    return out;
}

// Возраст кэша индекса в часах (unix или ISO scanned_at)
double index_age_hours(const std::string& scanned_raw) {
    if (scanned_raw.empty()) {
        return 1e9;
    }
    try {
        const bool all_digits = std::all_of(scanned_raw.begin(), scanned_raw.end(),
                                            [](unsigned char ch) { return std::isdigit(ch); });
        std::chrono::system_clock::time_point scanned_tp;
        if (all_digits) {
            const auto t = static_cast<std::time_t>(std::stoll(scanned_raw));
            scanned_tp = std::chrono::system_clock::from_time_t(t);
        } else {
            std::tm tm{};
            std::istringstream ss(scanned_raw);
            ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
            if (ss.fail()) {
                return 1e9;
            }
            scanned_tp = std::chrono::system_clock::from_time_t(std::mktime(&tm));
        }
        const auto now = std::chrono::system_clock::now();
        const auto sec = std::chrono::duration_cast<std::chrono::seconds>(now - scanned_tp).count();
        return static_cast<double>(sec) / 3600.0;
    } catch (...) {
        return 1e9;
    }
}

// Пробует загрузить свежий кэш apps_index.json
std::vector<AppEntry> try_load_cached_index() {
    std::vector<AppEntry> index;
    try {
        const auto path = config().apps_index_path;
        if (!std::filesystem::exists(path)) {
            return index;
        }
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        if (j.value("index_version", 0) != 4) {
            return index;
        }
        const auto scanned = j.value("scanned_at", "");
        if (index_age_hours(scanned) > config().app_index_max_age_hours) {
            JLOG_INFO("Кэш индекса устарел");
            return index;
        }
        for (const auto& item : j.value("apps", nlohmann::json::array())) {
            AppEntry e;
            e.display_name = item.value("display_name", "");
            e.normalized_name = item.value("normalized_name", "");
            e.launch_path = item.value("launch_path", "");
            e.source = item.value("source", "");
            if (!e.display_name.empty()) {
                index.push_back(std::move(e));
            }
        }
    } catch (const std::exception& e) {
        JLOG_WARN("try_load_cached_index: %s", e.what());
        index.clear();
    }
    return index;
}

}  // namespace

std::vector<AppEntry> build_app_index(bool include_uwp) {
    try {
        auto entries = scan_start_menu();
        if (include_uwp) {
            entries = merge_entries(entries, scan_uwp_apps());
        }
        JLOG_INFO("Построен индекс приложений: %zu записей", entries.size());
        return entries;
    } catch (const std::exception& e) {
        JLOG_ERROR("build_app_index: %s", e.what());
        return {};
    }
}

bool save_app_index(const std::vector<AppEntry>& entries) {
    try {
        ensure_data_dirs();
        nlohmann::json payload;
        payload["index_version"] = 4;
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        payload["scanned_at"] = std::to_string(t);
        nlohmann::json apps = nlohmann::json::array();
        for (const auto& e : entries) {
            apps.push_back({{"display_name", e.display_name},
                            {"normalized_name", e.normalized_name},
                            {"launch_path", e.launch_path},
                            {"source", e.source}});
        }
        payload["apps"] = apps;
        std::ofstream out(config().apps_index_path);
        out << payload.dump(2);
        JLOG_INFO("Сохранён apps_index.json (%zu)", entries.size());
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("save_app_index: %s", e.what());
        return false;
    }
}

std::pair<bool, std::string> delete_app_index() {
    try {
        const auto path = config().apps_index_path;
        if (!std::filesystem::exists(path)) {
            return {false, "Файл индекса не найден"};
        }
        std::filesystem::remove(path);
        JLOG_INFO("Индекс приложений удалён");
        return {true, "Индекс приложений удалён"};
    } catch (const std::exception& e) {
        JLOG_ERROR("delete_app_index: %s", e.what());
        return {false, e.what()};
    }
}

std::vector<AppEntry> load_app_index() {
    std::vector<AppEntry> index;
    try {
        const auto path = config().apps_index_path;
        if (!std::filesystem::exists(path)) {
            JLOG_WARN("Индекс приложений не найден: %s", path.string().c_str());
            return index;
        }
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        for (const auto& item : j.value("apps", nlohmann::json::array())) {
            AppEntry e;
            e.display_name = item.value("display_name", "");
            e.normalized_name = item.value("normalized_name", "");
            e.launch_path = item.value("launch_path", "");
            e.source = item.value("source", "");
            if (!e.display_name.empty()) {
                index.push_back(std::move(e));
            }
        }
        JLOG_INFO("Загружен индекс приложений (%zu)", index.size());
    } catch (const std::exception& e) {
        JLOG_ERROR("Ошибка загрузки apps_index: %s", e.what());
    }
    return index;
}

std::vector<AppEntry> load_or_build_index(bool force_rescan) {
    try {
        if (!force_rescan) {
            auto cached = try_load_cached_index();
            if (!cached.empty()) {
                if (config().app_scan_uwp) {
                    const int uwp_count = static_cast<int>(
                        std::count_if(cached.begin(), cached.end(),
                                      [](const AppEntry& e) { return e.source == "uwp"; }));
                    if (uwp_count == 0) {
                        JLOG_INFO("В кэше нет UWP — пересканирование");
                    } else {
                        JLOG_INFO("Загружен кэш индекса (%zu)", cached.size());
                        return cached;
                    }
                } else {
                    JLOG_INFO("Загружен кэш индекса (%zu)", cached.size());
                    return cached;
                }
            }
        }
        auto entries = build_app_index(config().app_scan_uwp);
        save_app_index(entries);
        return entries;
    } catch (const std::exception& e) {
        JLOG_ERROR("load_or_build_index: %s", e.what());
        return {};
    }
}

FindResult find_app(const std::string& query, float min_score) {
    FindResult result;
    const auto norm = strutil::normalize_text(query);
    if (norm.empty()) {
        return result;
    }

    const auto index = load_app_index();
    float best = 0.0f;
    float second = 0.0f;
    std::optional<AppEntry> best_entry;

    const float thr = min_score >= 0 ? min_score : threshold_for(norm);

    for (const auto& entry : index) {
        const float s = score_match(norm, entry);
        if (s > best) {
            second = best;
            best = s;
            best_entry = entry;
        } else if (s > second) {
            second = s;
        }
    }

    if (!best_entry || best < thr) {
        return result;
    }
    if (best < 1.0f && second >= thr && (best - second) < 0.1f) {
        result.ambiguous = true;
        return result;
    }
    result.entry = best_entry;
    return result;
}

bool matches_known_app_alias(const std::string& text) {
    const auto normalized = strutil::normalize_text(text);
    if (normalized.empty()) {
        return false;
    }
    static const char* standalone[] = {
        "spotify", "steam", "discord", "capcut", "cupcut", "cursor", "telegram", "chrome",
        "firefox", "obs", "xbox", "wemod", "warp", "valorant", "hiddify", "ea", "rockstar",
        "yandex", "minecraft", "cs2", "dota",
    };
    for (const auto& word : strutil::split_words(normalized)) {
        for (const auto* name : standalone) {
            if (word == name) {
                return true;
            }
        }
    }
    return false;
}

std::string launch_app(const AppEntry& entry) {
    try {
        if (entry.launch_path.rfind("http", 0) == 0) {
            win::open_url(entry.launch_path);
        } else {
            const int len = MultiByteToWideChar(CP_UTF8, 0, entry.launch_path.c_str(), -1, nullptr, 0);
            std::wstring wpath(len - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, entry.launch_path.c_str(), -1, wpath.data(), len);
            win::shell_open(wpath);
        }
        JLOG_INFO("Запущено: %s", entry.display_name.c_str());
        return "Открываю " + entry.display_name + ", сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("launch_app: %s", e.what());
        return "Не удалось открыть приложение, сэр.";
    }
}

// Возвращает имена приложений для initial_prompt Whisper
std::vector<std::string> get_top_app_names_for_prompt(int limit) {
    std::vector<std::string> result;
    try {
        const auto entries = load_or_build_index();
        static const char* kPriority[] = {
            "steam", "spotify", "discord", "chrome", "capcut", "ea", "warp",
            "cloudflare", "telegram", "cursor", "xbox", "valorant", "riot",
            "wemod", "yandex", "rockstar", "obs", "hiddify",
        };
        std::vector<std::string> priority;
        std::vector<std::string> rest;
        std::set<std::string> seen;

        for (const auto& entry : entries) {
            const auto name = strutil::trim(entry.display_name);
            if (name.empty() || seen.count(name)) {
                continue;
            }
            seen.insert(name);
            bool is_priority = false;
            for (const auto* key : kPriority) {
                if (entry.normalized_name.find(key) != std::string::npos) {
                    is_priority = true;
                    break;
                }
            }
            if (is_priority) {
                priority.push_back(name);
            } else {
                rest.push_back(name);
            }
        }

        auto append = [&](const std::vector<std::string>& src) {
            for (const auto& name : src) {
                if (static_cast<int>(result.size()) >= limit) {
                    return;
                }
                result.push_back(name);
            }
        };
        append(priority);
        append(rest);
    } catch (const std::exception& e) {
        JLOG_WARN("get_top_app_names_for_prompt: %s", e.what());
    }
    return result;
}

}  // namespace jarbis::commands
