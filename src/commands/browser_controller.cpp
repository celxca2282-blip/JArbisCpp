#include "jarbis/commands/browser_controller.hpp"

#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/win_exec.hpp"

#include <map>
#include <regex>
#include <sstream>

namespace jarbis::commands {

namespace {

const std::map<std::string, std::pair<std::string, std::string>, std::greater<>>& site_aliases() {
    static const std::map<std::string, std::pair<std::string, std::string>, std::greater<>> sites = {
        {"youtube", {"YouTube", "https://www.youtube.com/"}},
        {"ютуб", {"YouTube", "https://www.youtube.com/"}},
        {"ютюб", {"YouTube", "https://www.youtube.com/"}},
        {"яндекс", {"Яндекс", "https://ya.ru/"}},
        {"google", {"Google", "https://www.google.com/"}},
        {"гугл", {"Google", "https://www.google.com/"}},
        {"gmail", {"Gmail", "https://mail.google.com/"}},
        {"вк", {"VK", "https://vk.com/"}},
        {"вконтакте", {"VK", "https://vk.com/"}},
        {"github", {"GitHub", "https://github.com/"}},
        {"гитхаб", {"GitHub", "https://github.com/"}},
        {"twitch", {"Twitch", "https://www.twitch.tv/"}},
        {"твич", {"Twitch", "https://www.twitch.tv/"}},
        {"chatgpt", {"ChatGPT", "https://chatgpt.com/"}},
        {"deepseek", {"DeepSeek", "https://chat.deepseek.com/"}},
        {"дипсик", {"DeepSeek", "https://chat.deepseek.com/"}},
    };
    return sites;
}

std::string strip_open_words(const std::string& text) {
    static const char* open_words[] = {
        "открой", "открыть", "запусти", "запуск", "крой", "пусти", "включи", "сайт", "страницу", "браузере",
        "браузер",
    };
    auto words = strutil::split_words(strutil::normalize_text(text));
    std::ostringstream os;
    bool first = true;
    for (const auto& w : words) {
        bool skip = false;
        for (const auto* ow : open_words) {
            if (w == ow) {
                skip = true;
                break;
            }
        }
        if (!skip) {
            if (!first) {
                os << ' ';
            }
            os << w;
            first = false;
        }
    }
    return os.str();
}

std::optional<std::pair<std::string, std::string>> best_site(const std::string& query) {
    const auto cleaned = strip_open_words(query);
    if (cleaned.empty()) {
        return std::nullopt;
    }
    for (const auto& [key, val] : site_aliases()) {
        if (cleaned.find(key) != std::string::npos || key.find(cleaned) != std::string::npos) {
            return val;
        }
    }
    return std::nullopt;
}

bool has_search_marker(const std::string& cleaned) {
    static const char* markers[] = {"найди", "поищи", "загугли", "погугли", "поиск", "найти в интернете"};
    for (const auto* m : markers) {
        if (cleaned.find(m) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string clean_search_query(const std::string& text) {
    auto cleaned = strutil::normalize_text(text);
    static const char* markers[] = {"найди", "поищи", "загугли", "погугли", "поиск", "найти в интернете"};
    for (const auto* m : markers) {
        size_t pos = 0;
        while ((pos = cleaned.find(m, pos)) != std::string::npos) {
            cleaned.replace(pos, std::strlen(m), " ");
            pos += 1;
        }
    }
    return strutil::trim(cleaned);
}

std::string url_encode(const std::string& s) {
    std::ostringstream os;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            os << c;
        } else if (c == ' ') {
            os << '+';
        } else {
            os << '%' << std::hex << std::uppercase << static_cast<int>(c);
        }
    }
    return os.str();
}

}  // namespace

std::string open_url_in_browser(const std::string& url) {
    try {
        if (win::open_url(url)) {
            JLOG_INFO("Открыт URL: %s", url.c_str());
            return "Открываю в браузере, сэр.";
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("open_url_in_browser: %s", e.what());
    }
    return "Не удалось открыть сайт, сэр.";
}

std::string open_web_search(const std::string& query) {
    const auto cleaned = clean_search_query(query);
    if (cleaned.empty()) {
        return "Не понял, что искать, сэр.";
    }
    const std::string url = "https://www.google.com/search?q=" + url_encode(cleaned);
    if (win::open_url(url)) {
        JLOG_INFO("Поиск: %s", cleaned.c_str());
        return "Ищу «" + cleaned + "» в браузере, сэр.";
    }
    return "Не удалось открыть поиск, сэр.";
}

std::optional<std::string> try_open_site_or_search(const std::string& text) {
    try {
        const auto cleaned = strutil::normalize_text(text);
        if (cleaned.empty()) {
            return std::nullopt;
        }

        if (has_search_marker(cleaned)) {
            return open_web_search(text);
        }

        if (strutil::has_open_verb(text) && (cleaned == "браузер" || cleaned.find("открой браузер") != std::string::npos ||
                                             cleaned.find("запусти браузер") != std::string::npos)) {
            return open_url_in_browser("https://www.google.com");
        }

        if (strutil::has_open_verb(text)) {
            if (auto site = best_site(text)) {
                return open_url_in_browser(site->second);
            }
        }

        static const std::regex url_re(R"(\b([\w-]+\.(?:ru|com|net|org|io|gg|tv|me|app|dev)(?:/[^\s]*)?)\b)");
        std::smatch m;
        if (std::regex_search(cleaned, m, url_re)) {
            std::string url = m[1].str();
            if (url.rfind("http", 0) != 0) {
                url = "https://" + url;
            }
            return open_url_in_browser(url);
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("try_open_site_or_search: %s", e.what());
    }
    return std::nullopt;
}

}  // namespace jarbis::commands
