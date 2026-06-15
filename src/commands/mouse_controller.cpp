#include "jarbis/commands/mouse_controller.hpp"

#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>

#include <algorithm>
#include <regex>

namespace jarbis::commands {

namespace {

constexpr DWORD kLeftDown = MOUSEEVENTF_LEFTDOWN;
constexpr DWORD kLeftUp = MOUSEEVENTF_LEFTUP;
constexpr DWORD kRightDown = MOUSEEVENTF_RIGHTDOWN;
constexpr DWORD kRightUp = MOUSEEVENTF_RIGHTUP;
constexpr DWORD kMiddleDown = MOUSEEVENTF_MIDDLEDOWN;
constexpr DWORD kMiddleUp = MOUSEEVENTF_MIDDLEUP;
constexpr DWORD kWheel = MOUSEEVENTF_WHEEL;
constexpr DWORD kXDown = MOUSEEVENTF_XDOWN;
constexpr DWORD kXUp = MOUSEEVENTF_XUP;
constexpr int kWheelDelta = 120;
constexpr int kXButton1 = XBUTTON1;
constexpr int kXButton2 = XBUTTON2;

int g_last_scroll_direction = 1;

std::string normalize_mouse_text(const std::string& text) {
    auto s = strutil::replace_yo(strutil::to_lower(text));
    for (char& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c)) {
            ch = ' ';
        }
    }
    return std::regex_replace(s, std::regex(R"(\s+)"), " ");
}

struct ButtonSpec {
    std::string name;
    DWORD down_flag;
    DWORD up_flag;
    DWORD data;
};

ButtonSpec button_from_text(const std::string& cleaned) {
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:прав\w*)(?:\s|$))"))) {
        return {"правую кнопку мыши", kRightDown, kRightUp, 0};
    }
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:средн\w*|колес\w*)(?:\s|$))")) &&
        !std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:крути|прокрути|скрол)\w*)"))) {
        return {"колёсико мыши", kMiddleDown, kMiddleUp, 0};
    }
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:боков\w*|сбоку|назад|x1|xbutton1)(?:\s|$))"))) {
        return {"боковую кнопку мыши", kXDown, kXUp, static_cast<DWORD>(kXButton1 << 16)};
    }
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:вперед|вперёд|x2|xbutton2)(?:\s|$))")) &&
        std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:кноп\w*|мыш)\w*)"))) {
        return {"вторую боковую кнопку мыши", kXDown, kXUp, static_cast<DWORD>(kXButton2 << 16)};
    }
    return {"левую кнопку мыши", kLeftDown, kLeftUp, 0};
}

void mouse_event_flags(DWORD flags, DWORD data = 0) {
    mouse_event(flags, 0, 0, data, 0);
}

int scroll_amount(const std::string& cleaned) {
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:чутка|чуть|немного|маленько)(?:\s|$))"))) {
        return 2;
    }
    if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:много|сильно|побольше)(?:\s|$))"))) {
        return 7;
    }
    std::smatch m;
    if (std::regex_search(cleaned, m, std::regex(R"((\d{1,2}))"))) {
        return std::max(1, std::min(20, std::stoi(m[1].str())));
    }
    return 4;
}

}  // namespace

std::optional<std::string> try_mouse_command(const std::string& text) {
    try {
        const auto cleaned = normalize_mouse_text(text);
        if (cleaned.empty()) {
            return std::nullopt;
        }

        const bool mentions_mouse =
            std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:мыш|кнопк|колес|скрол|прокрут|крут)\w*)"));
        const bool repeat_scroll = std::regex_search(
            cleaned, std::regex(R"((?:^|\s)(?:еще|ещё)(?:\s|$).*(?:прокрут|крут|скрол))"));
        if (!mentions_mouse && !repeat_scroll) {
            return std::nullopt;
        }

        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:крути|прокрути|скрол|прокрут)\w*)")) ||
            std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:еще|ещё)(?:\s|$))"))) {
            int direction = g_last_scroll_direction;
            if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:вверх|назад|наверх|обратно)(?:\s|$))"))) {
                direction = 1;
            } else if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:вниз|вперед|вперёд|ниже)(?:\s|$))"))) {
                direction = -1;
            }
            const int amount = scroll_amount(cleaned);
            g_last_scroll_direction = direction;
            mouse_event_flags(kWheel, static_cast<DWORD>(direction * kWheelDelta * amount));
            JLOG_INFO("Mouse wheel dir=%d amount=%d", direction, amount);
            return "Прокручиваю, сэр.";
        }

        const auto btn = button_from_text(cleaned);
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:отпусти|отпустить|отпускай|отожми)(?:\s|$))"))) {
            mouse_event_flags(btn.up_flag, btn.data);
            JLOG_INFO("Mouse release: %s", btn.name.c_str());
            return "Отпускаю " + btn.name + ", сэр.";
        }
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:зажми|зажать|удержи|удерживай)(?:\s|$))"))) {
            mouse_event_flags(btn.down_flag, btn.data);
            JLOG_INFO("Mouse hold: %s", btn.name.c_str());
            return "Зажимаю " + btn.name + ", сэр.";
        }
        if (std::regex_search(cleaned, std::regex(R"((?:^|\s)(?:нажми|нажать|клик|кликни|щёлкни|щелкни)(?:\s|$))"))) {
            mouse_event_flags(btn.down_flag, btn.data);
            mouse_event_flags(btn.up_flag, btn.data);
            JLOG_INFO("Mouse click: %s", btn.name.c_str());
            return "Нажимаю " + btn.name + ", сэр.";
        }
        return std::nullopt;
    } catch (const std::exception& e) {
        JLOG_ERROR("try_mouse_command: %s", e.what());
        return "Не удалось выполнить команду мыши, сэр.";
    }
}

std::string execute_mouse_exec(const std::string& command_id) {
    const auto colon = command_id.find(':');
    const std::string action = colon == std::string::npos ? command_id : command_id.substr(0, colon);
    std::string payload = colon == std::string::npos ? "" : command_id.substr(colon + 1);
    for (char& ch : payload) {
        if (ch == '_') {
            ch = ' ';
        }
    }

    std::string text;
    if (action.find("mouse_hold") == 0) {
        text = "зажми " + payload;
    } else if (action.find("mouse_release") == 0) {
        text = "отпусти " + payload;
    } else if (action.find("mouse_scroll") == 0) {
        text = "прокрути " + payload;
    } else {
        text = "нажми " + payload + " мыши";
    }
    if (auto result = try_mouse_command(text)) {
        return *result;
    }
    return "Не удалось выполнить команду мыши, сэр.";
}

}  // namespace jarbis::commands
