#pragma once

#include <string>
#include <vector>

namespace jarbis::strutil {

std::string to_lower(std::string s);
std::string trim(const std::string& s);
std::string replace_yo(std::string s);
std::string normalize_text(const std::string& text);
std::vector<std::string> split_words(const std::string& text);
bool contains_substr(const std::string& haystack, const std::string& needle);
bool has_open_verb(const std::string& text);

}  // namespace jarbis::strutil
