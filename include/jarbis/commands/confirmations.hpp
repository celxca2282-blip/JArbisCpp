#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

// true = да, false = нет, nullopt = неясно
std::optional<bool> parse_confirmation(const std::string& text);

}  // namespace jarbis::commands
