#include "jarbis/commands/window_manager.hpp"

#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <vector>

#pragma comment(lib, "psapi.lib")

namespace jarbis::commands {

namespace {

const std::map<std::string, std::vector<std::string>, std::greater<>>& process_aliases() {
    static const std::map<std::string, std::vector<std::string>, std::greater<>> map = {
        {"discord", {"discord.exe"}},
        {"дискорд", {"discord.exe"}},
        {"chrome", {"chrome.exe"}},
        {"хром", {"chrome.exe"}},
        {"firefox", {"firefox.exe"}},
        {"edge", {"msedge.exe"}},
        {"steam", {"steam.exe"}},
        {"стим", {"steam.exe"}},
        {"spotify", {"spotify.exe"}},
        {"telegram", {"telegram.exe"}},
        {"телеграм", {"telegram.exe"}},
        {"cursor", {"cursor.exe"}},
        {"курсор", {"cursor.exe"}},
        {"obs", {"obs64.exe", "obs32.exe"}},
        {"valorant", {"valorant.exe", "valorant-win64-shipping.exe"}},
        {"capcut", {"capcut.exe"}},
        {"wemod", {"wemod.exe"}},
    };
    return map;
}

std::string extract_target(const std::string& text, bool minimize) {
    auto cleaned = strutil::normalize_text(text);
    static const char* close_stop[] = {
        "закрой", "закрыть", "закрою", "заверши", "выключи", "убери", "приложение", "программу", "окно", "окна",
        "игру", "игра", "сайт", "вкладку", "все",
    };
    static const char* min_stop[] = {
        "сверни", "свернуть", "минимизируй", "минимизировать", "спрячь", "убери", "окно", "окна", "приложение",
        "программу", "игру", "все",
    };
    const auto* stops = minimize ? min_stop : close_stop;
    const size_t stop_count = minimize ? 12 : 14;

    for (const auto& [alias, _] : process_aliases()) {
        if (cleaned.find(alias) != std::string::npos) {
            return alias;
        }
    }

    auto words = strutil::split_words(cleaned);
    std::ostringstream os;
    bool first = true;
    for (const auto& w : words) {
        bool skip = false;
        for (size_t i = 0; i < stop_count; ++i) {
            if (w == stops[i]) {
                skip = true;
                break;
            }
        }
        if (!skip) {
            if (!first) {
                os << ' ';
            }
            os << w;
            first = false;
        }
    }
    return os.str();
}

std::vector<std::string> exe_names_for_target(const std::string& target) {
    const auto low = strutil::to_lower(target);
    const auto& aliases = process_aliases();
    if (const auto it = aliases.find(low); it != aliases.end()) {
        return it->second;
    }
    for (const auto& [key, exes] : aliases) {
        if (low.find(key) != std::string::npos || key.find(low) != std::string::npos) {
            return exes;
        }
    }
    const auto entry = find_app(target);
    if (entry.entry && !entry.entry->launch_path.empty()) {
        const auto& path = entry.entry->launch_path;
        const auto pos = path.find_last_of("\\/");
        if (pos != std::string::npos) {
            return {strutil::to_lower(path.substr(pos + 1))};
        }
    }
    return {};
}

std::string process_name_from_pid(DWORD pid) {
    char path[MAX_PATH]{};
    const HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) {
        return {};
    }
    DWORD size = MAX_PATH;
    if (!QueryFullProcessImageNameA(proc, 0, path, &size)) {
        CloseHandle(proc);
        return {};
    }
    CloseHandle(proc);
    const std::string full(path);
    const auto pos = full.find_last_of("\\/");
    return pos == std::string::npos ? strutil::to_lower(full) : strutil::to_lower(full.substr(pos + 1));
}

struct EnumCtx {
    std::vector<std::string> exe_names;
    std::set<HWND> hwnds;
};

BOOL CALLBACK enum_proc(HWND hwnd, LPARAM lp) {
    auto* ctx = reinterpret_cast<EnumCtx*>(lp);
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) {
        return TRUE;
    }
    const auto exe = process_name_from_pid(pid);
    for (const auto& name : ctx->exe_names) {
        if (exe == name) {
            ctx->hwnds.insert(hwnd);
            break;
        }
    }
    return TRUE;
}

std::set<HWND> find_windows(const std::string& target) {
    const auto exes = exe_names_for_target(target);
    if (exes.empty()) {
        return {};
    }
    EnumCtx ctx{exes, {}};
    EnumWindows(enum_proc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.hwnds;
}

std::string hwnd_title_utf8(HWND hwnd) {
    wchar_t title[512]{};
    if (GetWindowTextW(hwnd, title, 512) <= 0) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, title, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) {
        return {};
    }
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, title, -1, out.data(), len, nullptr, nullptr);
    return out;
}

bool should_manage_window(HWND hwnd) {
    if (!IsWindow(hwnd)) {
        return false;
    }
    const auto t = strutil::to_lower(hwnd_title_utf8(hwnd));
    if (t.empty() || t == "program manager" || t.find("windows input experience") != std::string::npos) {
        return false;
    }
    return true;
}

struct ManageEnumCtx {
    std::vector<HWND> hwnds;
};

BOOL CALLBACK enum_manageable_proc(HWND hwnd, LPARAM lp) {
    auto* ctx = reinterpret_cast<ManageEnumCtx*>(lp);
    if (should_manage_window(hwnd)) {
        ctx->hwnds.push_back(hwnd);
    }
    return TRUE;
}

std::vector<HWND> enum_manageable_windows() {
    ManageEnumCtx ctx;
    EnumWindows(enum_manageable_proc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.hwnds;
}

void restore_hwnd(HWND hwnd) {
    ShowWindow(hwnd, SW_RESTORE);
}

bool resize_hwnd(HWND hwnd, double scale) {
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) {
        return false;
    }
    const int width = std::max(320L, rect.right - rect.left);
    const int height = std::max(240L, rect.bottom - rect.top);
    const int new_width = std::max(320, static_cast<int>(width * scale));
    const int new_height = std::max(240, static_cast<int>(height * scale));
    const int center_x = rect.left + width / 2;
    const int center_y = rect.top + height / 2;
    const int new_left = center_x - new_width / 2;
    const int new_top = center_y - new_height / 2;
    return SetWindowPos(hwnd, nullptr, new_left, new_top, new_width, new_height, SWP_NOZORDER | SWP_NOACTIVATE) != 0;
}

std::string act_on_windows(const std::string& query, bool minimize) {
    const auto target = extract_target(query, minimize);
    if (target.empty()) {
        return minimize ? "Не удалось определить, что свернуть, сэр."
                        : "Не удалось определить, что закрыть, сэр.";
    }

    const auto low = strutil::to_lower(target);
    if (low == "все" || low.find("все окна") != std::string::npos) {
        return minimize ? "Сворачивание всех окон пока не реализовано, сэр."
                        : "Закрытие всех окон пока не реализовано, сэр.";
    }

    const auto hwnds = find_windows(target);
    if (hwnds.empty()) {
        return "«" + target + "» сейчас не открыт, сэр.";
    }

    int count = 0;
    for (HWND hwnd : hwnds) {
        if (minimize) {
            ShowWindow(hwnd, SW_MINIMIZE);
        } else {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        ++count;
    }

    const auto verb = minimize ? "Сворачиваю" : "Закрываю";
    JLOG_INFO("%s %s (%d окон)", verb, target.c_str(), count);
    return verb + std::string(" ") + target + ", сэр.";
}

}  // namespace

std::string close_app_windows(const std::string& query) {
    try {
        return act_on_windows(query, false);
    } catch (const std::exception& e) {
        JLOG_ERROR("close_app_windows: %s", e.what());
        return "Не удалось закрыть приложение, сэр.";
    }
}

std::string minimize_app_windows(const std::string& query) {
    try {
        return act_on_windows(query, true);
    } catch (const std::exception& e) {
        JLOG_ERROR("minimize_app_windows: %s", e.what());
        return "Не удалось свернуть приложение, сэр.";
    }
}

std::optional<std::string> try_close_local(const std::string& text) {
    if (!core::has_close_verb(text)) {
        return std::nullopt;
    }
    return close_app_windows(text);
}

std::optional<std::string> try_minimize_local(const std::string& text) {
    if (!core::has_minimize_verb(text)) {
        return std::nullopt;
    }
    return minimize_app_windows(text);
}

bool is_all_windows_query(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    static const char* markers[] = {"все окна", "все окно", "все приложения", "все программы", "все окошки"};
    for (const auto* m : markers) {
        if (cleaned.find(m) != std::string::npos) {
            return true;
        }
    }
    return cleaned == "все" || cleaned.find("все окна") != std::string::npos;
}

std::string restore_all_windows() {
    try {
        int restored = 0;
        for (HWND hwnd : enum_manageable_windows()) {
            if (IsIconic(hwnd)) {
                restore_hwnd(hwnd);
                ++restored;
            }
        }
        if (restored == 0) {
            return "Нет свёрнутых окон, сэр.";
        }
        JLOG_INFO("Восстановлено окон: %d", restored);
        return "Восстанавливаю " + std::to_string(restored) + " окон, сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("restore_all_windows: %s", e.what());
        return "Не удалось восстановить окна, сэр.";
    }
}

std::string restore_app_windows(const std::string& query) {
    try {
        if (is_all_windows_query(query)) {
            return restore_all_windows();
        }
        const auto target = extract_target(query, false);
        if (target.empty()) {
            return "Не удалось определить, что восстановить, сэр.";
        }
        const auto hwnds = find_windows(target);
        if (hwnds.empty()) {
            return "«" + target + "» сейчас не открыт, сэр.";
        }
        int restored = 0;
        for (HWND hwnd : hwnds) {
            if (IsIconic(hwnd)) {
                restore_hwnd(hwnd);
                ++restored;
            }
        }
        if (restored == 0) {
            return "«" + target + "» не свёрнут, сэр.";
        }
        JLOG_INFO("Восстановлено %d окон для %s", restored, target.c_str());
        return "Восстанавливаю " + target + ", сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("restore_app_windows: %s", e.what());
        return "Не удалось восстановить окно, сэр.";
    }
}

std::optional<std::string> try_restore_local(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    const bool restore_verb =
        std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:восстанов\w*|разверн\w*|верни)(?:\s|$))"));
    if (!restore_verb && !strutil::has_open_verb(text)) {
        return std::nullopt;
    }
    if (!is_all_windows_query(text) && !restore_verb) {
        return std::nullopt;
    }
    if (is_all_windows_query(text)) {
        return restore_all_windows();
    }
    if (restore_verb) {
        return restore_app_windows(text);
    }
    return std::nullopt;
}

std::optional<std::string> try_resize_window(const std::string& text) {
    try {
        const auto cleaned = strutil::normalize_text(text);
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:мыш|кнопк|колес|скрол|прокрут|крут)\w*)"))) {
            return std::nullopt;
        }
        if (!std::regex_search(
                cleaned,
                std::regex(R"((?:^|\s)(?:размер|поменьше|меньше|побольше|больше|увелич\w*|уменьш\w*|сильнее|намного)(?:\s|$))"))) {
            return std::nullopt;
        }

        double scale = 0.0;
        std::string word;
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:поменьше|меньше|уменьш\w*|сильнее|намного)(?:\s|$))"))) {
            scale = std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:намного|сильнее|ещё|еще)(?:\s|$))")) ? 0.7 : 0.85;
            word = "Уменьшаю";
        } else if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:побольше|больше|увелич\w*)(?:\s|$))"))) {
            scale = std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:намного|сильнее|ещё|еще)(?:\s|$))")) ? 1.3 : 1.15;
            word = "Увеличиваю";
        } else {
            return std::nullopt;
        }

        std::vector<HWND> hwnds;
        const auto target = extract_target(text, false);
        if (!target.empty() && target != "все") {
            const auto found = find_windows(target);
            hwnds.assign(found.begin(), found.end());
        } else {
            const HWND fg = GetForegroundWindow();
            if (fg) {
                hwnds.push_back(fg);
            }
        }
        if (hwnds.empty()) {
            return "Не нашёл окно для изменения размера, сэр.";
        }

        int changed = 0;
        for (HWND hwnd : hwnds) {
            if (resize_hwnd(hwnd, scale)) {
                ++changed;
            }
        }
        if (changed == 0) {
            return "Не удалось изменить размер окна, сэр.";
        }
        JLOG_INFO("Изменён размер %d окон (scale=%.2f)", changed, scale);
        return word + " окно, сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("try_resize_window: %s", e.what());
        return "Не удалось изменить размер окна, сэр.";
    }
}

}  // namespace jarbis::commands
