#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

std::optional<std::string> try_mouse_command(const std::string& text);

// EXEC: mouse_click:left и т.д.
std::string execute_mouse_exec(const std::string& command_id);

}  // namespace jarbis::commands
