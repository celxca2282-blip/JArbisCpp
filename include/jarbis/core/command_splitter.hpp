#pragma once

#include <string>
#include <vector>

namespace jarbis::core {

// Разбивает составную фразу на несколько команд
std::vector<std::string> split_compound_commands(const std::string& text);

// Склеивает ответы нескольких команд для TTS
std::string merge_command_responses(const std::vector<std::string>& responses);

}  // namespace jarbis::core
