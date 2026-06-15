#include "jarbis/commands/commands_module.hpp"

#include "jarbis/ai/memory_module.hpp"
#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/commands/audio_mixer.hpp"
#include "jarbis/commands/browser_controller.hpp"
#include "jarbis/commands/command_registry.hpp"
#include "jarbis/commands/keyboard_controller.hpp"
#include "jarbis/commands/mouse_controller.hpp"
#include "jarbis/commands/scenario_runner.hpp"
#include "jarbis/commands/scenario_store.hpp"
#include "jarbis/commands/skills.hpp"
#include "jarbis/commands/user_apps_store.hpp"
#include "jarbis/commands/window_manager.hpp"
#include "jarbis/core/command_splitter.hpp"
#include "jarbis/core/session_memory.hpp"
#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/win_exec.hpp"

#include <windows.h>

#include <cstring>
#include <regex>

namespace jarbis::commands {

const char* NEEDS_LOCK_CONFIRMATION = "__NEEDS_LOCK_CONFIRMATION__";

namespace {

bool phrase_match(const std::string& cleaned, const std::string& phrase) {
    return cleaned.find(strutil::normalize_text(phrase)) != std::string::npos;
}

bool word_match(const std::vector<std::string>& words, const std::string& trigger) {
    const auto t = strutil::normalize_text(trigger);
    for (const auto& w : words) {
        if (w == t) {
            return true;
        }
    }
    return false;
}

bool matches_triggers(const std::string& cleaned, const std::vector<std::string>& triggers) {
    const auto words = strutil::split_words(cleaned);
    for (const auto& tr : triggers) {
        const auto n = strutil::normalize_text(tr);
        if (n.find(' ') != std::string::npos) {
            if (phrase_match(cleaned, n)) {
                return true;
            }
        } else if (word_match(words, n)) {
            return true;
        }
    }
    return false;
}

bool is_reserved_app_query(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    static const std::regex patterns[] = {
        std::regex(R"(настрой)", std::regex::icase),
        std::regex(R"(стройк)", std::regex::icase),
        std::regex(R"(калькулятор|calc)", std::regex::icase),
        std::regex(R"(блокнот)", std::regex::icase),
        std::regex(R"(paint|паинт|пейнт)", std::regex::icase),
        std::regex(R"(проводник)", std::regex::icase),
        std::regex(R"(командн.*строк|консоль|терминал)", std::regex::icase),
        std::regex(R"(диспетчер|task manager|taskmgr)", std::regex::icase),
        std::regex(R"(браузер)", std::regex::icase),
        std::regex(R"(browser)", std::regex::icase),
    };
    for (const auto& re : patterns) {
        if (std::regex_search(cleaned, re)) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> match_fuzzy_settings(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    // «громкость N%» — не открываем настройки звука
    if (cleaned.find("громк") != std::string::npos || cleaned.find("тиш") != std::string::npos ||
        cleaned.find("volume") != std::string::npos) {
        if (cleaned.find('%') != std::string::npos ||
            cleaned.find("процент") != std::string::npos) {
            return std::nullopt;
        }
    }
    for (const auto& [keys, cmd] : fuzzy_rules()) {
        for (const auto& k : keys) {
            if (cleaned.find(k) != std::string::npos) {
                return cmd;
            }
        }
    }
    // «звук» только если явно настройки
    if (cleaned.find("звук") != std::string::npos &&
        (cleaned.find("настрой") != std::string::npos || cleaned.find("windows") != std::string::npos)) {
        return std::string("open_settings_sound");
    }
    return std::nullopt;
}

bool looks_like_conversation(const std::string& text) {
    static const char* patterns[] = {
        "хорошая работа", "молодец", "спасибо", "погугл", "google", "найди в интернет",
        "что такое", "расскажи", "привет", "как дела",
    };
    const auto n = strutil::normalize_text(text);
    for (const auto* p : patterns) {
        if (n.find(p) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> try_open_app_by_intent(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    if (!core::looks_like_launch_intent(cleaned) || strutil::has_open_verb(text)) {
        return std::nullopt;
    }
    if (match_fuzzy_settings(text)) {
        return std::nullopt;
    }
    const auto result = resolve_and_launch_app(text, text);
    if (result.ambiguous) {
        return result.message;
    }
    if (result.message) {
        JLOG_INFO("Локальный запуск по intent: %s", text.c_str());
        return *result.message;
    }
    return std::nullopt;
}

std::optional<std::string> try_open_app(const std::string& text) {
    if (looks_like_conversation(text)) {
        return std::nullopt;
    }
    if (!strutil::has_open_verb(text)) {
        return std::nullopt;
    }
    if (is_reserved_app_query(text) || match_fuzzy_settings(text)) {
        return std::nullopt;
    }
    auto q = strutil::normalize_text(text);
    for (const auto& prefix : {"открой ", "открыть ", "запусти ", "запустить ", "включи "}) {
        const auto pos = q.find(prefix);
        if (pos != std::string::npos) {
            q = strutil::trim(q.substr(pos + strlen(prefix)));
            break;
        }
    }
    if (q.empty()) {
        return std::nullopt;
    }
    const auto result = resolve_and_launch_app(q, text);
    if (result.ambiguous) {
        return result.message;
    }
    if (result.message) {
        JLOG_INFO("Локальный запуск: %s", q.c_str());
        return *result.message;
    }
    return std::nullopt;
}

}  // namespace

std::string execute_command(const std::string& command_id) {
    try {
        if (command_id.rfind("volume_", 0) == 0) {
            const auto num = command_id.substr(7);
            int pct = std::stoi(num);
            if (win::set_master_volume_percent(pct)) {
                return "Установил громкость на " + num + " процентов, сэр.";
            }
            return "Не удалось изменить громкость, сэр.";
        }
        if (command_id == "get_weather") {
            return get_weather();
        }
        if (command_id.rfind("app_", 0) == 0 || command_id.rfind("audio_", 0) == 0 ||
            command_id == "list_audio_sessions") {
            return execute_audio_command(command_id);
        }
        if (command_id == "get_time") {
            return get_time();
        }
        if (command_id == "open_explorer") {
            win::open_explorer();
            return settings_response(command_id);
        }
        if (command_id == "open_notepad") {
            win::open_notepad();
            return settings_response(command_id);
        }
        if (command_id == "open_calculator") {
            win::open_calculator();
            return settings_response(command_id);
        }
        if (command_id == "open_cmd") {
            win::open_cmd();
            return settings_response(command_id);
        }
        if (command_id == "open_task_manager") {
            win::open_task_manager();
            return settings_response(command_id);
        }
        if (command_id == "open_browser") {
            win::open_browser();
            return settings_response(command_id);
        }
        if (command_id == "lock_pc") {
            return NEEDS_LOCK_CONFIRMATION;
        }
        if (command_id.rfind("open_settings", 0) == 0 || command_id == "open_paint") {
            if (command_id == "open_paint") {
                win::open_paint();
            } else {
                win::open_settings(settings_target(command_id));
            }
            return settings_response(command_id);
        }
        if (command_id == "media_play_pause") {
            keybd_event(VK_MEDIA_PLAY_PAUSE, 0, 0, 0);
            keybd_event(VK_MEDIA_PLAY_PAUSE, 0, KEYEVENTF_KEYUP, 0);
            return "Переключаю воспроизведение, сэр.";
        }
        if (command_id == "media_next") {
            keybd_event(VK_MEDIA_NEXT_TRACK, 0, 0, 0);
            keybd_event(VK_MEDIA_NEXT_TRACK, 0, KEYEVENTF_KEYUP, 0);
            return "Следующий трек, сэр.";
        }
        if (command_id == "volume_mute") {
            if (set_master_mute(true)) {
                return "Звук выключен, сэр.";
            }
            return "Не удалось выключить звук, сэр.";
        }
        if (command_id == "restore_all_windows") {
            return restore_all_windows();
        }
        if (command_id.rfind("keyboard_", 0) == 0) {
            return execute_keyboard_exec(command_id);
        }
        if (command_id.rfind("mouse_", 0) == 0) {
            return execute_mouse_exec(command_id);
        }
        if (command_id.rfind("resize_window", 0) == 0) {
            const auto payload = command_id.find(':') != std::string::npos ? command_id.substr(command_id.find(':') + 1) : "";
            const std::string text =
                (payload.find("small") != std::string::npos || payload.find("less") != std::string::npos)
                    ? "сделай окно поменьше"
                    : "сделай окно побольше";
            if (auto result = try_resize_window(text)) {
                return *result;
            }
            return "Не удалось изменить размер окна, сэр.";
        }
        if (command_id == "clear_memory") {
            core::clear_session_memory();
            return ai::clear_user_memory();
        }
        if (command_id == "start_work" || command_id.rfind("run_scenario:", 0) == 0) {
            const std::string scenario_id =
                command_id.rfind("run_scenario:", 0) == 0 ? command_id.substr(13) : "preset-start-work";
            return run_scenario(scenario_id);
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("execute_command %s: %s", command_id.c_str(), e.what());
    }
    return "Не удалось выполнить команду, сэр.";
}

std::string open_app_by_query(const std::string& query, const std::string& stt_text) {
    if (stt_text.empty()) {
        const auto result = resolve_and_launch_app(query, query);
        if (result.ambiguous && result.message) {
            return *result.message;
        }
        if (result.message) {
            return *result.message;
        }
    } else {
        auto stt_found = find_app(stt_text);
        auto llm_found = find_app(query);
        if (stt_found.entry && llm_found.entry &&
            stt_found.entry->normalized_name != llm_found.entry->normalized_name) {
            JLOG_WARN("LLM OPEN_APP не совпал со STT, предпочитаю STT");
            return launch_app(*stt_found.entry);
        }
        const auto result = resolve_and_launch_app(query, stt_text);
        if (result.ambiguous && result.message) {
            return *result.message;
        }
        if (result.message) {
            return *result.message;
        }
    }
    return "Приложение «" + query + "» не найдено, сэр.";
}

std::string open_app_from_stt_text(const std::string& text) {
    try {
        if (is_reserved_app_query(text)) {
            return "Приложение не найдено, сэр.";
        }
        for (const auto& token : extract_app_tokens(text, text)) {
            const auto result = resolve_and_launch_app(token, text);
            if (result.ambiguous && result.message) {
                return *result.message;
            }
            if (result.message) {
                return *result.message;
            }
        }
        const auto result = resolve_and_launch_app(text, text);
        if (result.ambiguous && result.message) {
            return *result.message;
        }
        if (result.message) {
            return *result.message;
        }
        const auto q = normalize_app_query(text);
        return "Приложение «" + (q.empty() ? text : q) + "» не найдено, сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("open_app_from_stt_text: %s", e.what());
        return "Не удалось открыть приложение, сэр.";
    }
}

std::string lock_workstation() {
    LockWorkStation();
    return "Компьютер заблокирован, сэр.";
}

std::optional<std::string> try_local_command_single(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    if (cleaned.empty()) {
        return std::nullopt;
    }

    if (auto session = core::try_session_answer(text)) {
        JLOG_INFO("Локальное совпадение: память сессии");
        return session;
    }

    if (auto site = try_open_site_or_search(text)) {
        JLOG_INFO("Локальное совпадение: сайт/поиск");
        return site;
    }

    if (auto user_app = find_user_app_by_voice(text)) {
        JLOG_INFO("Локальное совпадение: ярлык %s", user_app->display_name.c_str());
        return launch_user_app(*user_app);
    }

    if (auto sc = find_scenario_by_voice(text)) {
        JLOG_INFO("Локальное совпадение: сценарий %s", sc->name.c_str());
        return run_scenario(sc->id);
    }

    if (auto audio_cmd = parse_local_audio_command(text)) {
        JLOG_INFO("Локальное совпадение: audio %s", audio_cmd->c_str());
        return execute_audio_command(*audio_cmd);
    }

    if (auto fuzzy = match_fuzzy_settings(text)) {
        JLOG_INFO("Локальное fuzzy: %s", fuzzy->c_str());
        return execute_command(*fuzzy);
    }

    if (auto mouse = try_mouse_command(text)) {
        JLOG_INFO("Локальное совпадение: мышь");
        return mouse;
    }

    if (auto keyboard = try_keyboard_command(text)) {
        JLOG_INFO("Локальное совпадение: клавиатура");
        return keyboard;
    }

    if (auto resize = try_resize_window(text)) {
        JLOG_INFO("Локальное совпадение: размер окна");
        return resize;
    }

    if (auto restore = try_restore_local(text)) {
        JLOG_INFO("Локальное совпадение: восстановление окон");
        return restore;
    }

    for (const auto& lp : local_phrases()) {
        if (lp.command_id == "media_play_pause" && strutil::has_open_verb(text)) {
            continue;
        }
        if (matches_triggers(cleaned, lp.phrases)) {
            JLOG_INFO("Локальное совпадение: %s", lp.command_id.c_str());
            return execute_command(lp.command_id);
        }
    }

    if (auto app = try_open_app_by_intent(text)) {
        return app;
    }

    if (auto close = try_close_local(text)) {
        JLOG_INFO("Локальное совпадение: закрытие окна");
        return close;
    }

    if (auto min = try_minimize_local(text)) {
        JLOG_INFO("Локальное совпадение: сворачивание окна");
        return min;
    }

    if (auto app = try_open_app(text)) {
        return app;
    }

    return std::nullopt;
}

std::optional<std::string> try_local_command(const std::string& text) {
    const auto parts = core::split_compound_commands(text);
    if (parts.size() > 1) {
        std::vector<std::string> responses;
        for (const auto& part : parts) {
            if (auto result = try_local_command_single(part)) {
                responses.push_back(*result);
            }
        }
        if (!responses.empty()) {
            JLOG_INFO("Локальное совпадение: составная команда (%zu частей)", responses.size());
            return core::merge_command_responses(responses);
        }
        return std::nullopt;
    }
    return try_local_command_single(text);
}

bool is_control_action(const std::string& action_name) {
    if (action_name.rfind("volume_", 0) == 0) {
        return true;
    }
    if (action_name.rfind("app_volume_", 0) == 0 || action_name.rfind("app_mute_", 0) == 0 ||
        action_name.rfind("app_unmute_", 0) == 0 || action_name.rfind("audio_device_", 0) == 0 ||
        action_name == "list_audio_sessions") {
        return true;
    }
    static const char* kControl[] = {
        "media_play_pause", "media_next", "volume_mute", "lock_pc", "get_weather", "get_time",
        "restore_all_windows",
    };
    for (const auto* id : kControl) {
        if (action_name == id) {
            return true;
        }
    }
    if (action_name.rfind("keyboard_", 0) == 0 || action_name.rfind("mouse_", 0) == 0 ||
        action_name.rfind("resize_window", 0) == 0) {
        return true;
    }
    return false;
}

}  // namespace jarbis::commands
