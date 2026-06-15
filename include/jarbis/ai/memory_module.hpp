#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace jarbis::ai {

bool save_memory_fact(const std::string& key, const std::string& value);
std::string clear_user_memory();
std::string get_memory_string();

}  // namespace jarbis::ai
