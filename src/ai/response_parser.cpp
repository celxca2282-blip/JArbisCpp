#include "jarbis/ai/response_parser.hpp"

#include "jarbis/util/string_utils.hpp"

#include <regex>
#include <unordered_set>

namespace jarbis::ai {

namespace {

void extract_tags(const std::string& text, const std::regex& re, std::vector<std::string>& out,
                  std::string& cleaned) {
    std::sregex_iterator it(text.begin(), text.end(), re);
    std::sregex_iterator end;
    for (; it != end; ++it) {
        out.push_back((*it)[1].str());
    }
    cleaned = std::regex_replace(cleaned, re, "");
}

void extract_bare_tags(const std::string& text, const std::regex& re, std::vector<std::string>& out,
                       std::string& cleaned) {
    std::sregex_iterator it(text.begin(), text.end(), re);
    std::sregex_iterator end;
    for (; it != end; ++it) {
        const std::string val = strutil::trim((*it)[1].str());
        if (!val.empty()) {
            out.push_back(val);
        }
    }
    cleaned = std::regex_replace(cleaned, re, "");
}

void extract_memory(const std::string& text, std::vector<std::pair<std::string, std::string>>& out,
                    std::string& cleaned) {
    static const std::regex mem_re(R"(\[SAVE_MEMORY:([^=\]]+)=([^\]]+)\])", std::regex::icase);
    std::sregex_iterator it(text.begin(), text.end(), mem_re);
    std::sregex_iterator end;
    for (; it != end; ++it) {
        out.emplace_back((*it)[1].str(), (*it)[2].str());
    }
    cleaned = std::regex_replace(cleaned, mem_re, "");
    static const std::regex bare_mem(R"(SAVE_MEMORY:([^=\n]+)=([^\n]+))", std::regex::icase);
    it = std::sregex_iterator(text.begin(), text.end(), bare_mem);
    for (; it != end; ++it) {
        out.emplace_back(strutil::trim((*it)[1].str()), strutil::trim((*it)[2].str()));
    }
    cleaned = std::regex_replace(cleaned, bare_mem, "");
}

void dedupe(std::vector<std::string>& items) {
    std::unordered_set<std::string> seen;
    std::vector<std::string> unique;
    for (const auto& s : items) {
        if (seen.insert(s).second) {
            unique.push_back(s);
        }
    }
    items.swap(unique);
}

}  // namespace

ParsedResponse parse_llm_response(const std::string& text) {
    ParsedResponse result;
    result.clean_text = text;

    static const std::regex exec_re(R"(\[EXEC:([^\]]+)\])", std::regex::icase);
    static const std::regex open_re(R"(\[OPEN_APP:([^\]]+)\])", std::regex::icase);
    static const std::regex close_re(R"(\[CLOSE_APP:([^\]]+)\])", std::regex::icase);
    static const std::regex minimize_re(R"(\[MINIMIZE_APP:([^\]]+)\])", std::regex::icase);
    static const std::regex search_re(R"(\[SEARCH:([^\]]+)\])", std::regex::icase);
    static const std::regex bare_exec(R"(EXEC:([^\n\[]+))", std::regex::icase);
    static const std::regex bare_open(R"(OPEN_APP:([^\n\[]+))", std::regex::icase);
    static const std::regex bare_close(R"(CLOSE_APP:([^\n\[]+))", std::regex::icase);
    static const std::regex bare_minimize(R"(MINIMIZE_APP:([^\n\[]+))", std::regex::icase);
    static const std::regex bare_search(R"(SEARCH:([^\n\[]+))", std::regex::icase);

    extract_tags(text, exec_re, result.exec_commands, result.clean_text);
    extract_tags(text, open_re, result.open_app_queries, result.clean_text);
    extract_tags(text, close_re, result.close_app_queries, result.clean_text);
    extract_tags(text, minimize_re, result.minimize_app_queries, result.clean_text);
    extract_tags(text, search_re, result.search_queries, result.clean_text);
    extract_bare_tags(result.clean_text, bare_exec, result.exec_commands, result.clean_text);
    extract_bare_tags(result.clean_text, bare_open, result.open_app_queries, result.clean_text);
    extract_bare_tags(result.clean_text, bare_close, result.close_app_queries, result.clean_text);
    extract_bare_tags(result.clean_text, bare_minimize, result.minimize_app_queries, result.clean_text);
    extract_bare_tags(result.clean_text, bare_search, result.search_queries, result.clean_text);
    extract_memory(text, result.memories_to_save, result.clean_text);

    dedupe(result.exec_commands);
    dedupe(result.open_app_queries);
    dedupe(result.close_app_queries);
    dedupe(result.minimize_app_queries);
    dedupe(result.search_queries);

    const auto start = result.clean_text.find_first_not_of(" \t\n\r");
    const auto end = result.clean_text.find_last_not_of(" \t\n\r");
    if (start != std::string::npos) {
        result.clean_text = result.clean_text.substr(start, end - start + 1);
    } else {
        result.clean_text.clear();
    }
    return result;
}

}  // namespace jarbis::ai
