#include "jarbis/commands/user_apps_store.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/win_exec.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <objbase.h>

#pragma comment(lib, "ole32.lib")

namespace jarbis::commands {

namespace {

float trigger_score(const std::string& text, const std::string& trigger) {
    if (text == trigger) {
        return 1.0f;
    }
    if (text.find(trigger) != std::string::npos || trigger.find(text) != std::string::npos) {
        return 0.92f;
    }
    return 0.0f;
}

UserApp parse_app(const nlohmann::json& j) {
    UserApp app;
    app.id = j.value("id", "");
    app.display_name = j.value("display_name", "");
    app.action_type = j.value("action_type", "exe");
    app.exe_path = j.value("exe_path", "");
    app.working_dir = j.value("working_dir", "");
    app.args = j.value("args", "");
    app.url = j.value("url", "");
    app.folder_path = j.value("folder_path", "");
    app.enabled = j.value("enabled", true);
    app.source = j.value("source", "manual");
    if (j.contains("voice_triggers")) {
        for (const auto& t : j["voice_triggers"]) {
            app.voice_triggers.push_back(t.get<std::string>());
        }
    }
    return app;
}

nlohmann::json app_to_json(const UserApp& app) {
    nlohmann::json j;
    j["id"] = app.id;
    j["display_name"] = app.display_name;
    j["action_type"] = app.action_type;
    j["exe_path"] = app.exe_path;
    j["working_dir"] = app.working_dir;
    j["args"] = app.args;
    j["url"] = app.url;
    j["folder_path"] = app.folder_path;
    j["voice_triggers"] = app.voice_triggers;
    j["enabled"] = app.enabled;
    j["source"] = app.source;
    return j;
}

std::string new_uuid() {
    GUID g{};
    if (CoCreateGuid(&g) != S_OK) {
        return "app-" + std::to_string(GetTickCount64());
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             static_cast<unsigned long>(g.Data1), g.Data2, g.Data3, g.Data4[0], g.Data4[1],
             g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}

std::vector<std::string> split_triggers(const std::string& raw) {
    std::vector<std::string> out;
    std::string part;
    for (char ch : raw) {
        if (ch == ',' || ch == ';' || ch == '\n') {
            const auto t = strutil::trim(part);
            if (!t.empty()) {
                out.push_back(strutil::normalize_text(t));
            }
            part.clear();
        } else {
            part += ch;
        }
    }
    const auto t = strutil::trim(part);
    if (!t.empty()) {
        out.push_back(strutil::normalize_text(t));
    }
    return out;
}

}  // namespace

std::vector<UserApp> load_user_apps() {
    std::vector<UserApp> list;
    try {
        const auto path = config().user_apps_path;
        if (!std::filesystem::exists(path)) {
            return list;
        }
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        for (const auto& item : j.value("apps", nlohmann::json::array())) {
            list.push_back(parse_app(item));
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("load_user_apps: %s", e.what());
    }
    return list;
}

bool save_user_apps(const std::vector<UserApp>& apps) {
    try {
        ensure_data_dirs();
        nlohmann::json payload;
        payload["version"] = 2;
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& app : apps) {
            arr.push_back(app_to_json(app));
        }
        payload["apps"] = arr;
        std::ofstream out(config().user_apps_path);
        out << payload.dump(2);
        JLOG_INFO("Сохранено user_apps (%zu)", apps.size());
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("save_user_apps: %s", e.what());
        return false;
    }
}

std::pair<std::optional<UserApp>, std::string> add_shortcut(
    const std::string& display_name,
    const std::string& action_type,
    const std::vector<std::string>& voice_triggers,
    const std::string& exe_path,
    const std::string& url,
    const std::string& folder_path,
    const std::string& source) {
    if (display_name.empty()) {
        return {std::nullopt, "Укажите название"};
    }
    if (voice_triggers.empty()) {
        return {std::nullopt, "Добавьте голосовые триггеры"};
    }
    UserApp app;
    app.id = new_uuid();
    app.display_name = display_name;
    app.action_type = action_type;
    app.voice_triggers = voice_triggers;
    app.source = source;
    app.enabled = true;

    if (action_type == "url") {
        app.url = url;
        if (!app.url.empty() && app.url.find("http") != 0) {
            app.url = "https://" + app.url;
        }
    } else if (action_type == "folder") {
        app.folder_path = folder_path;
        if (!std::filesystem::exists(app.folder_path)) {
            return {std::nullopt, "Папка не найдена"};
        }
    } else {
        app.exe_path = exe_path;
        if (!std::filesystem::exists(app.exe_path)) {
            return {std::nullopt, "Файл .exe не найден"};
        }
        app.working_dir = std::filesystem::path(app.exe_path).parent_path().string();
    }

    auto apps = load_user_apps();
    apps.push_back(app);
    if (!save_user_apps(apps)) {
        return {std::nullopt, "Не удалось сохранить"};
    }
    return {app, ""};
}

bool delete_user_app(const std::string& app_id) {
    auto apps = load_user_apps();
    const auto old_size = apps.size();
    apps.erase(std::remove_if(apps.begin(), apps.end(),
                              [&](const UserApp& a) { return a.id == app_id; }),
               apps.end());
    if (apps.size() == old_size) {
        return false;
    }
    return save_user_apps(apps);
}

int count_manual_apps() {
    int n = 0;
    for (const auto& app : load_user_apps()) {
        if (app.source == "manual") {
            ++n;
        }
    }
    return n;
}

int count_scanned_apps() {
    int n = 0;
    for (const auto& app : load_user_apps()) {
        if (app.source == "game_scan") {
            ++n;
        }
    }
    return n;
}

int delete_manual_apps() {
    auto apps = load_user_apps();
    int removed = 0;
    std::vector<UserApp> kept;
    for (const auto& app : apps) {
        if (app.source == "manual") {
            ++removed;
        } else {
            kept.push_back(app);
        }
    }
    if (removed > 0) {
        save_user_apps(kept);
    }
    return removed;
}

int delete_scanned_apps() {
    auto apps = load_user_apps();
    int removed = 0;
    std::vector<UserApp> kept;
    for (const auto& app : apps) {
        if (app.source == "game_scan") {
            ++removed;
        } else {
            kept.push_back(app);
        }
    }
    if (removed > 0) {
        save_user_apps(kept);
    }
    return removed;
}

int import_game_candidates(const std::vector<GameCandidate>& candidates) {
    int added = 0;
    auto apps = load_user_apps();
    std::set<std::string> existing_paths;
    for (const auto& a : apps) {
        existing_paths.insert(a.exe_path);
    }
    for (const auto& game : candidates) {
        if (existing_paths.count(game.exe_path)) {
            continue;
        }
        UserApp app;
        app.id = new_uuid();
        app.display_name = game.display_name;
        app.action_type = "exe";
        app.exe_path = game.exe_path;
        app.working_dir = std::filesystem::path(game.exe_path).parent_path().string();
        app.source = "game_scan";
        app.enabled = true;
        const auto name_lower = strutil::to_lower(game.display_name);
        app.voice_triggers = {"открой " + name_lower, "запусти " + name_lower};
        apps.push_back(app);
        existing_paths.insert(game.exe_path);
        ++added;
    }
    if (added > 0) {
        save_user_apps(apps);
    }
    return added;
}

std::optional<UserApp> get_user_app_by_id(const std::string& id) {
    for (const auto& app : load_user_apps()) {
        if (app.id == id) {
            return app;
        }
    }
    return std::nullopt;
}

std::optional<UserApp> find_user_app_by_voice(const std::string& text) {
    const auto norm = strutil::normalize_text(text);
    if (norm.empty()) {
        return std::nullopt;
    }
    float best_score = 0.0f;
    std::optional<UserApp> best;
    for (const auto& app : load_user_apps()) {
        if (!app.enabled) {
            continue;
        }
        for (const auto& tr : app.voice_triggers) {
            const float s = trigger_score(norm, strutil::normalize_text(tr));
            if (s > best_score) {
                best_score = s;
                best = app;
            }
        }
    }
    if (best && best_score >= 0.82f) {
        return best;
    }
    return std::nullopt;
}

std::string launch_user_app(const UserApp& app) {
    try {
        if (app.action_type == "url") {
            std::string url = app.url;
            if (!url.empty() && url.find("http") != 0) {
                url = "https://" + url;
            }
            win::open_url(url);
            JLOG_INFO("Открыта ссылка: %s", app.display_name.c_str());
            return "Открываю " + app.display_name + ", сэр.";
        }
        if (app.action_type == "folder") {
            win::shell_open(std::wstring(app.folder_path.begin(), app.folder_path.end()));
            return "Открываю папку " + app.display_name + ", сэр.";
        }
        // exe
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::wstring cmd = std::wstring(app.exe_path.begin(), app.exe_path.end());
        if (!app.args.empty()) {
            cmd += L" " + std::wstring(app.args.begin(), app.args.end());
        }
        std::wstring cwd = app.working_dir.empty()
                               ? std::wstring(std::filesystem::path(app.exe_path).parent_path().wstring())
                               : std::wstring(app.working_dir.begin(), app.working_dir.end());
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                           cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            JLOG_INFO("Запущена программа: %s", app.display_name.c_str());
            return "Открываю " + app.display_name + ", сэр.";
        }
        return "Не удалось открыть " + app.display_name + ", сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("launch_user_app: %s", e.what());
        return "Не удалось открыть " + app.display_name + ", сэр.";
    }
}

}  // namespace jarbis::commands
