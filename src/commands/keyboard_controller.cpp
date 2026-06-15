#include "jarbis/commands/keyboard_controller.hpp"

#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>

#include <algorithm>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <vector>

namespace jarbis::commands {

namespace {

std::set<std::string> g_held_keys;

std::string normalize_keyboard_text(const std::string& text) {
    auto s = strutil::replace_yo(strutil::to_lower(text));
    for (char& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c) && ch != '+') {
            ch = ' ';
        }
    }
    return std::regex_replace(s, std::regex(R"(\s+)"), " ");
}

const std::map<std::string, WORD>& key_aliases() {
    static const std::map<std::string, WORD> map = {
        {"enter", VK_RETURN}, {"энтер", VK_RETURN}, {"ent", VK_RETURN},
        {"space", VK_SPACE}, {"пробел", VK_SPACE},
        {"esc", VK_ESCAPE}, {"escape", VK_ESCAPE}, {"эскейп", VK_ESCAPE},
        {"tab", VK_TAB}, {"таб", VK_TAB},
        {"delete", VK_DELETE}, {"del", VK_DELETE},
        {"backspace", VK_BACK}, {"бэкспейс", VK_BACK},
        {"insert", VK_INSERT}, {"home", VK_HOME}, {"end", VK_END},
        {"pageup", VK_PRIOR}, {"page up", VK_PRIOR},
        {"pagedown", VK_NEXT}, {"page down", VK_NEXT},
        {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT},
        {"f1", VK_F1}, {"f2", VK_F2}, {"f3", VK_F3}, {"f4", VK_F4},
        {"f5", VK_F5}, {"f6", VK_F6}, {"f7", VK_F7}, {"f8", VK_F8},
        {"f9", VK_F9}, {"f10", VK_F10}, {"f11", VK_F11}, {"f12", VK_F12},
    };
    return map;
}

const std::map<std::string, WORD>& mod_aliases() {
    static const std::map<std::string, WORD> map = {
        {"ctrl", VK_CONTROL}, {"control", VK_CONTROL}, {"контрол", VK_CONTROL},
        {"shift", VK_SHIFT}, {"шифт", VK_SHIFT},
        {"alt", VK_MENU}, {"альт", VK_MENU},
        {"win", VK_LWIN}, {"windows", VK_LWIN}, {"вин", VK_LWIN},
    };
    return map;
}

std::optional<WORD> map_token(const std::string& token) {
    const auto low = strutil::to_lower(token);
    if (const auto it = mod_aliases().find(low); it != mod_aliases().end()) {
        return it->second;
    }
    if (const auto it = key_aliases().find(low); it != key_aliases().end()) {
        return it->second;
    }
    if (low.size() == 1 && std::isalnum(static_cast<unsigned char>(low[0]))) {
        const SHORT vk = VkKeyScanA(static_cast<char>(low[0]));
        if (vk != -1) {
            return static_cast<WORD>(vk & 0xFF);
        }
    }
    if (std::regex_match(low, std::regex(R"(f\d{1,2})"))) {
        const int num = std::stoi(low.substr(1));
        if (num >= 1 && num <= 24) {
            return static_cast<WORD>(VK_F1 + num - 1);
        }
    }
    return std::nullopt;
}

std::vector<WORD> parse_key_tokens(const std::string& text) {
    auto cleaned = normalize_keyboard_text(text);
    cleaned = std::regex_replace(
        cleaned,
        std::regex(
            R"((?:^|\s)(?:нажми|нажмите|нажать|жми|зажми|зажать|удерживай|удержи|отпусти|отпускай|отпустить|клавиш\w*|комбинац\w*|кнопк\w*)(?:\s|$))"),
        " ");
    cleaned = std::regex_replace(cleaned, std::regex(R"(\s+)"), " ");
    cleaned = strutil::trim(cleaned);
    std::replace(cleaned.begin(), cleaned.end(), '+', ' ');

    static const char* fillers[] = {"а", "и", "на", "ну", "ка", "пожалуйста", "не", "без"};
    std::vector<WORD> keys;
    for (const auto& token : strutil::split_words(cleaned)) {
        bool skip = false;
        for (const auto* f : fillers) {
            if (token == f) {
                skip = true;
                break;
            }
        }
        if (skip) {
            continue;
        }
        if (auto vk = map_token(token)) {
            keys.push_back(*vk);
        }
    }
    return keys;
}

void send_vk(WORD vk, bool down) {
    INPUT inp{};
    inp.type = INPUT_KEYBOARD;
    inp.ki.wVk = vk;
    if (!down) {
        inp.ki.dwFlags = KEYEVENTF_KEYUP;
    }
    SendInput(1, &inp, sizeof(INPUT));
}

void press_combo(const std::vector<WORD>& keys) {
    for (WORD vk : keys) {
        send_vk(vk, true);
    }
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        send_vk(*it, false);
    }
}

void hold_keys(const std::vector<WORD>& keys) {
    for (WORD vk : keys) {
        send_vk(vk, true);
        g_held_keys.insert(std::to_string(vk));
    }
}

void release_keys(const std::vector<WORD>& keys) {
    for (WORD vk : keys) {
        send_vk(vk, false);
        g_held_keys.erase(std::to_string(vk));
    }
}

bool is_release_request(const std::string& cleaned) {
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:зажми|зажать|удерживай|удержи)(?:\s|$))"))) {
        return false;
    }
    return std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:отпусти|отпускай|отпустить)(?:\s|$))"));
}

bool is_keyboard_command(const std::string& cleaned) {
    return std::regex_search(
        cleaned,
        std::regex(
            R"((?:^|\s)(?:нажми|нажмите|нажать|жми|зажми|зажать|удерживай|удержи|отпусти|отпускай|отпустить|клавиш\w*|комбинац\w*)(?:\s|$))"));
}

}  // namespace

std::optional<std::string> try_keyboard_command(const std::string& text) {
    try {
        const auto cleaned = normalize_keyboard_text(text);
        if (cleaned.empty() || !is_keyboard_command(cleaned)) {
            return std::nullopt;
        }

        const auto keys = parse_key_tokens(text);
        if (keys.empty()) {
            return "Не удалось распознать клавишу, сэр.";
        }

        if (is_release_request(cleaned)) {
            release_keys(keys);
            JLOG_INFO("Keyboard release (%zu keys)", keys.size());
            return "Отпускаю клавиши, сэр.";
        }
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:зажми|зажать|удерживай|удержи)(?:\s|$))"))) {
            hold_keys(keys);
            JLOG_INFO("Keyboard hold (%zu keys)", keys.size());
            return "Зажимаю клавиши, сэр.";
        }

        press_combo(keys);
        JLOG_INFO("Keyboard press (%zu keys)", keys.size());
        return "Нажимаю клавиши, сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("try_keyboard_command: %s", e.what());
        return "Не удалось нажать клавишу, сэр.";
    }
}

std::string execute_keyboard_exec(const std::string& command_id) {
    if (command_id.rfind("keyboard_", 0) != 0) {
        return "Не удалось выполнить команду, сэр.";
    }
    const auto tail = command_id.substr(9);
    const auto colon = tail.find(':');
    if (colon == std::string::npos) {
        return "Не удалось выполнить команду, сэр.";
    }
    const auto action = tail.substr(0, colon);
    auto payload = tail.substr(colon + 1);
    for (char& ch : payload) {
        if (ch == ':') {
            ch = ' ';
        }
    }
    std::string verb;
    if (action == "press") {
        verb = "нажми ";
    } else if (action == "hold") {
        verb = "зажми ";
    } else if (action == "release") {
        verb = "отпусти ";
    } else {
        return "Не удалось выполнить команду, сэр.";
    }
    if (auto result = try_keyboard_command(verb + payload)) {
        return *result;
    }
    return "Не удалось нажать клавишу, сэр.";
}

}  // namespace jarbis::commands
