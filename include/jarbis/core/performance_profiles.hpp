#pragma once

#include <string>
#include <utility>
#include <vector>

namespace jarbis {

struct Config;

namespace core {

constexpr const char* MODE_FAST = "fast";
constexpr const char* MODE_QUALITY = "quality";
constexpr const char* MODE_HARD = "hard";

// Приводит строку к fast | quality | hard
std::string normalize_performance_mode(const std::string& value);

// Текст, если в fast mode команда не распознана локально
const char* fast_mode_fallback_message();

// Возвращает (бейдж, цвет hex) для GUI
std::pair<std::string, std::string> get_mode_badge(const std::string& mode = "");

// Метаданные режима для карточек в настройках
struct ModeUiInfo {
    const char* badge;
    const char* title;
    const char* icon;
    const char* tagline;
    const char* hint;
    const char* color;
};

const ModeUiInfo& mode_ui_info(const std::string& mode);

// Переключает режим и сохраняет в gui_settings.json
void set_performance_mode(const std::string& mode);

// STT-ключи для записи в .env при смене режима fast/quality/hard
std::vector<std::pair<std::string, std::string>> stt_env_overrides(const std::string& mode,
                                                                    const std::string& quality_model);

}  // namespace core
}  // namespace jarbis
