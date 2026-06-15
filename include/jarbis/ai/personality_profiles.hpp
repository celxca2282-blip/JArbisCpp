#pragma once

#include <string>

namespace jarbis::ai {

std::string normalize_personality(const std::string& value);
std::string effective_personality_mode();
bool is_shard_hard();
bool uses_openrouter();
std::string get_llm_personality_addon();

// Текст бейджа и цвет (#hex) для HUD
std::pair<std::string, std::string> get_personality_badge(const std::string& mode = "");

}  // namespace jarbis::ai
