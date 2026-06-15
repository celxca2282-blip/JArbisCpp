#include "jarbis/util/string_utils.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace jarbis::strutil {

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string replace_yo(std::string s) {
    // UTF-8: ё = D1 91, Ё = D0 81 → е/Е
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (i + 1 < s.size() && static_cast<unsigned char>(s[i]) == 0xD1 &&
            static_cast<unsigned char>(s[i + 1]) == 0x91) {
            out += static_cast<char>(0xD0);
            out += static_cast<char>(0xB5);
            i += 2;
        } else if (i + 1 < s.size() && static_cast<unsigned char>(s[i]) == 0xD0 &&
                   static_cast<unsigned char>(s[i + 1]) == 0x81) {
            out += static_cast<char>(0xD0);
            out += static_cast<char>(0x95);
            i += 2;
        } else {
            out += s[i++];
        }
    }
    return out;
}

std::string normalize_text(const std::string& text) {
    auto s = trim(text);
    s = replace_yo(to_lower(s));
    // убираем пунктуацию по краям
    while (!s.empty() && (s.back() == '.' || s.back() == ',' || s.back() == '!' || s.back() == '?')) {
        s.pop_back();
    }
    return trim(s);
}

std::vector<std::string> split_words(const std::string& text) {
    std::vector<std::string> words;
    std::istringstream iss(text);
    std::string w;
    while (iss >> w) {
        words.push_back(w);
    }
    return words;
}

bool contains_substr(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

bool has_open_verb(const std::string& text) {
    static const char* verbs[] = {
        "открой", "открыть", "открывай", "запусти", "запустить", "запускай",
        "включи", "включить", "включай", "open", "launch", "start",
    };
    const auto norm = normalize_text(text);
    for (const auto* v : verbs) {
        if (contains_substr(norm, v)) {
            return true;
        }
    }
    return false;
}

}  // namespace jarbis::strutil
