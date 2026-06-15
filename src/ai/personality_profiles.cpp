#include "jarbis/ai/personality_profiles.hpp"

#include "jarbis/config.hpp"

#include <algorithm>

namespace jarbis::ai {

std::string normalize_personality(const std::string& value) {
    if (value.empty()) {
        return "normal";
    }
    std::string text = value;
    std::transform(text.begin(), text.end(), text.begin(), ::tolower);
    for (auto& ch : text) {
        if (ch == '-') {
            ch = '_';
        }
    }
    if (text == "default" || text == "standard") {
        return "normal";
    }
    if (text == "soft" || text == "shard") {
        return "shard_soft";
    }
    if (text == "hard" || text == "toxic") {
        return "shard_hard";
    }
    if (text == "normal" || text == "shard_soft" || text == "shard_hard") {
        return text;
    }
    return "normal";
}

std::string effective_personality_mode() {
    auto mode = normalize_personality(config().personality_mode);
    if (mode == "shard_hard" && !config().shard_hard_consent) {
        return "normal";
    }
    return mode;
}

bool is_shard_hard() {
    return effective_personality_mode() == "shard_hard";
}

bool uses_openrouter() {
    return !is_shard_hard();
}

std::string get_llm_personality_addon() {
    const auto mode = normalize_personality(config().personality_mode);
    if (mode == "shard_soft") {
        return "Тон: самоироничный ассистент. Шути над собой, не оскорбляй пользователя. "
               "Лёгкий сарказм, 1–2 коротких предложения.";
    }
    return "Тон: вежливый лаконичный ассистент. Лёгкая ирония допустима, без грубости и мата.";
}

std::pair<std::string, std::string> get_personality_badge(const std::string& mode) {
    const auto key = mode.empty() ? effective_personality_mode() : normalize_personality(mode);
    if (key == "shard_soft") {
        return {"SHARD SOFT", "#9b8cff"};
    }
    if (key == "shard_hard") {
        return {"SHARD HARD", "#ff4d6d"};
    }
    return {"NORMAL", "#00d4ff"};
}

}  // namespace jarbis::ai
