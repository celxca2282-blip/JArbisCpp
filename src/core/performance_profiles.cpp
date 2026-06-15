#include "jarbis/core/performance_profiles.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace jarbis::core {

namespace {

struct ModeUi {
    const char* badge;
    const char* color;
    const char* icon;
    const char* title;
    const char* tagline;
    const char* hint;
};

const ModeUi& mode_ui(const std::string& mode) {
    static const ModeUi fast{"⚡ FAST", "#ffb020", "⚡", "Быстрый", "Мгновенный отклик",
                             "Whisper small · без LLM"};
    static const ModeUi quality{"◆ QUALITY", "#00d4ff", "◆", "Качество", "Баланс скорости и точности",
                                "Whisper medium · LLM"};
    static const ModeUi hard{"🔥 HARD", "#ff6b35", "🔥", "Хард", "Максимум точности",
                             "Whisper medium+ · повтор STT · полный LLM"};
    if (mode == MODE_FAST) {
        return fast;
    }
    if (mode == MODE_HARD) {
        return hard;
    }
    return quality;
}

std::string lower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

}  // namespace

std::string normalize_performance_mode(const std::string& value) {
    if (value.empty()) {
        return MODE_QUALITY;
    }
    const auto text = lower(value);
    if (text == MODE_FAST || text == "1" || text == "быстрый" || text == "быстрый режим") {
        return MODE_FAST;
    }
    if (text == MODE_HARD || text == "3" || text == "хард" || text == "max" || text == "maximum") {
        return MODE_HARD;
    }
    if (text == MODE_QUALITY || text == "2" || text == "качество") {
        return MODE_QUALITY;
    }
    return MODE_QUALITY;
}

const char* fast_mode_fallback_message() {
    return "В быстром режиме доступны только заготовленные команды, сэр. "
           "Переключите режим на «Качество» или «Хард» для диалога с ИИ.";
}

std::pair<std::string, std::string> get_mode_badge(const std::string& mode) {
    const auto key = normalize_performance_mode(mode.empty() ? config().performance_mode : mode);
    const auto& ui = mode_ui(key);
    return {ui.badge, ui.color};
}

void set_performance_mode(const std::string& mode) {
    try {
        const auto normalized = normalize_performance_mode(mode);
        auto& c = config();
        c.performance_mode = normalized;
        JLOG_INFO("Режим JArbis: %s", mode_ui(normalized).badge);

        nlohmann::json j;
        if (std::filesystem::exists(c.gui_settings_path)) {
            std::ifstream in(c.gui_settings_path);
            in >> j;
        }
        if (!j.is_object()) {
            j = nlohmann::json::object();
        }
        j["performance_mode"] = normalized;
        std::ofstream out(c.gui_settings_path);
        out << j.dump(2);
    } catch (const std::exception& e) {
        JLOG_ERROR("set_performance_mode: %s", e.what());
    }
}

std::vector<std::pair<std::string, std::string>> stt_env_overrides(const std::string& mode,
                                                                    const std::string& quality_model) {
    const auto key = normalize_performance_mode(mode);
    if (key == MODE_FAST) {
        return {{"STT_MODEL_NAME", "small"},
                {"STT_SILENCE_DURATION_SEC", "0.9"},
                {"STT_POST_ACTIVATION_DELAY_SEC", "0.3"},
                {"STT_BEAM_SIZE", "3"},
                {"STT_RETRY_ON_LOW_CONFIDENCE", "0"},
                {"STT_WAIT_SPEECH_TIMEOUT_SEC", "4.0"},
                {"STT_MAX_RECORD_DURATION_SEC", "12.0"},
                {"STT_LOW_CONFIDENCE_THRESHOLD", "-0.82"}};
    }
    if (key == MODE_HARD) {
        std::string model = quality_model.empty() ? "medium" : quality_model;
        if (model == "tiny" || model == "base" || model == "small") {
            model = "medium";
        }
        return {{"STT_MODEL_NAME", model},
                {"STT_SILENCE_DURATION_SEC", "1.25"},
                {"STT_POST_ACTIVATION_DELAY_SEC", "0.5"},
                {"STT_BEAM_SIZE", "5"},
                {"STT_RETRY_ON_LOW_CONFIDENCE", "1"},
                {"STT_WAIT_SPEECH_TIMEOUT_SEC", "6.5"},
                {"STT_MAX_RECORD_DURATION_SEC", "18.0"},
                {"STT_LOW_CONFIDENCE_THRESHOLD", "-0.88"}};
    }
    const std::string model = quality_model.empty() ? "medium" : quality_model;
    return {{"STT_MODEL_NAME", model}};
}

const ModeUiInfo& mode_ui_info(const std::string& mode) {
    static const ModeUiInfo fast_info{"⚡ FAST", "Быстрый", "⚡", "Мгновенный отклик",
                                      "Whisper small · без LLM", "#ffb020"};
    static const ModeUiInfo quality_info{"◆ QUALITY", "Качество", "◆", "Баланс скорости и точности",
                                         "Whisper medium · LLM", "#00d4ff"};
    static const ModeUiInfo hard_info{"🔥 HARD", "Хард", "🔥", "Максимум точности",
                                      "Whisper medium+ · повтор STT", "#ff6b35"};
    const auto key = normalize_performance_mode(mode);
    if (key == MODE_FAST) {
        return fast_info;
    }
    if (key == MODE_HARD) {
        return hard_info;
    }
    return quality_info;
}

}  // namespace jarbis::core
