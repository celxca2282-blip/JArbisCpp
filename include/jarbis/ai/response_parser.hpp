#pragma once

#include <string>
#include <utility>
#include <vector>

namespace jarbis::ai {

struct ParsedResponse {
    std::string clean_text;
    std::vector<std::string> exec_commands;
    std::vector<std::string> open_app_queries;
    std::vector<std::string> close_app_queries;
    std::vector<std::string> minimize_app_queries;
    std::vector<std::string> search_queries;
    std::vector<std::pair<std::string, std::string>> memories_to_save;
};

ParsedResponse parse_llm_response(const std::string& text);

}  // namespace jarbis::ai
