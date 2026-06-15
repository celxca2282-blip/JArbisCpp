#include "jarbis/core/command_splitter.hpp"

#include "jarbis/util/string_utils.hpp"

#include <algorithm>
#include <regex>
#include <sstream>
#include <vector>

namespace jarbis::core {

namespace {

const std::regex kActionVerbs(
    R"((?:^|\s)(открой|открыть|открою|открывай|запусти|запуск|крой|пусти|включи|включай|включить|закрой|закрыть|закрою|закрывай|сверни|свернуть|минимизируй|выключи|останови|нажми|зажми|отпусти|отожми|прокрути|крути|скрол|загугли|погугли|найди|поищи|восстанови|разверни|верни|сделай|увеличь|уменьши)\w*)",
    std::regex::icase);

}  // namespace

std::vector<std::string> split_compound_commands(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    if (cleaned.empty()) {
        return {text};
    }

    std::vector<std::smatch> matches;
    auto begin = std::sregex_iterator(cleaned.begin(), cleaned.end(), kActionVerbs);
    const auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        matches.push_back(*it);
    }
    if (matches.size() <= 1) {
        return {text};
    }

    std::vector<std::string> parts;
    for (size_t i = 0; i < matches.size(); ++i) {
        size_t start = static_cast<size_t>(matches[i].position());
        if (start < cleaned.size() && cleaned[start] == ' ') {
            ++start;
        }
        const size_t seg_end = (i + 1 < matches.size()) ? static_cast<size_t>(matches[i + 1].position())
                                                        : cleaned.size();
        std::string segment = cleaned.substr(start, seg_end - start);
        segment = strutil::trim(segment);
        segment = std::regex_replace(segment, std::regex(R"(\s+и\s*$)"), "");
        segment = strutil::trim(segment);
        if (!segment.empty()) {
            parts.push_back(segment);
        }
    }
    return parts.size() >= 2 ? parts : std::vector<std::string>{text};
}

std::string merge_command_responses(const std::vector<std::string>& responses) {
    std::vector<std::string> unique;
    for (const auto& response : responses) {
        const auto cleaned = strutil::trim(response);
        if (!cleaned.empty() &&
            std::find(unique.begin(), unique.end(), cleaned) == unique.end()) {
            unique.push_back(cleaned);
        }
    }
    if (unique.empty()) {
        return "Не удалось выполнить команду, сэр.";
    }
    if (unique.size() == 1) {
        return unique[0];
    }
    std::ostringstream os;
    for (size_t i = 0; i < unique.size(); ++i) {
        if (i > 0) {
            os << ' ';
        }
        os << unique[i];
    }
    return os.str();
}

}  // namespace jarbis::core
