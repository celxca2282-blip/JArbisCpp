#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

std::optional<std::string> try_keyboard_command(const std::string& text);

// EXEC: keyboard_press:ctrl+c и т.д.
std::string execute_keyboard_exec(const std::string& command_id);

}  // namespace jarbis::commands
