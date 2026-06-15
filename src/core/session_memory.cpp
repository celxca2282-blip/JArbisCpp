#include "jarbis/core/session_memory.hpp"

#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <deque>
#include <map>
#include <regex>
#include <sstream>

namespace jarbis::core {

namespace {

constexpr int kMaxActions = 12;

struct SessionAction {
    std::string kind;
    std::string detail;
    std::string user_text;
    std::string response;
};

std::deque<SessionAction>& actions() {
    static std::deque<SessionAction> store;
    return store;
}

const std::map<std::string, std::string>& action_labels() {
    static const std::map<std::string, std::string> labels = {
        {"open_app", "открыл"},   {"close_app", "закрыл"}, {"minimize_app", "свернул"},
        {"volume", "громкость"},  {"music", "музыка"},     {"system", "команда"},
        {"other", "действие"},
    };
    return labels;
}

std::string label_for(const std::string& kind) {
    const auto it = action_labels().find(kind);
    return it != action_labels().end() ? it->second : kind;
}

void push_action(SessionAction action) {
    if (action.detail.empty() && action.user_text.empty()) {
        return;
    }
    auto& store = actions();
    store.push_back(std::move(action));
    while (static_cast<int>(store.size()) > kMaxActions) {
        store.pop_front();
    }
}

std::optional<std::pair<std::string, std::string>> infer_from_exchange(const std::string& user_text,
                                                                         const std::string& response) {
    const auto user = strutil::normalize_text(user_text);
    const auto resp = strutil::normalize_text(response);

    if (std::regex_search(user, std::regex(R"(\b(закрой|закрыть|заверши)\w*)"))) {
        std::smatch m;
        if (std::regex_search(response, m, std::regex(R"(«([^»]+)»|приложение\s+(\S+))"))) {
            const std::string detail = m[1].matched ? m[1].str() : m[2].str();
            return std::make_pair("close_app", detail);
        }
        return std::make_pair("close_app", user);
    }
    if (std::regex_search(user, std::regex(R"(\b(сверни|минимиз)\w*)"))) {
        return std::make_pair("minimize_app", user);
    }
    if (std::regex_search(user, std::regex(R"(\b(громк\w*|volume)\b)")) || resp.find("громкость") != std::string::npos) {
        std::smatch m;
        const std::string combined = user + " " + resp;
        if (std::regex_search(combined, m, std::regex(R"((\d{1,3})\s*(?:%|процент))"))) {
            return std::make_pair("volume", m[1].str() + "%");
        }
        return std::make_pair("volume", user.empty() ? resp.substr(0, 40) : user);
    }
    if (std::regex_search(user, std::regex(R"(\b(трек|музык\w*)\b)"))) {
        return std::make_pair("music", user);
    }
    std::smatch open_m;
    if (std::regex_search(resp, open_m,
                          std::regex(R"((?:открываю|запускаю|открыл|запустил)\s+([^,]+))"))) {
        return std::make_pair("open_app", strutil::trim(open_m[1].str()));
    }
    if (std::regex_search(user, std::regex(R"(\b(откр|запуст|крой|пусти|грой|включ)\w*)"))) {
        auto detail = std::regex_replace(user, std::regex("^(открой|запусти|крой|пусти|грой|включи)\\s+"), "");
        detail = strutil::trim(detail);
        if (!detail.empty()) {
            return std::make_pair("open_app", detail);
        }
    }
    if (!resp.empty() && resp.find("не удалось") == std::string::npos &&
        resp.find("не расслышал") == std::string::npos) {
        return std::make_pair("system", user.empty() ? resp.substr(0, 60) : user.substr(0, 60));
    }
    return std::nullopt;
}

std::string format_recent_for_speech(int limit = 5) {
    const auto& store = actions();
    if (store.empty()) {
        return "За эту сессию я ещё ничего не делал, сэр.";
    }
    std::vector<std::string> parts;
    const int start = std::max(0, static_cast<int>(store.size()) - limit);
    for (int i = static_cast<int>(store.size()) - 1; i >= start; --i) {
        const auto& action = store[static_cast<size_t>(i)];
        const auto label = label_for(action.kind);
        const auto detail = action.detail.empty() ? action.user_text : action.detail;
        if (action.kind == "volume") {
            parts.push_back("установил " + label + " " + detail);
        } else {
            parts.push_back(label + " " + detail);
        }
    }
    if (parts.size() == 1) {
        return "Последнее действие: я " + parts[0] + ", сэр.";
    }
    std::ostringstream os;
    os << "Недавно я ";
    const int n = std::min(3, static_cast<int>(parts.size()));
    for (int i = 0; i < n; ++i) {
        if (i > 0) {
            os << ", ";
        }
        os << parts[static_cast<size_t>(i)];
    }
    os << ", сэр.";
    return os.str();
}

std::string format_open_apps_for_speech(int limit = 5) {
    std::vector<std::string> names;
    const auto& store = actions();
    for (int i = static_cast<int>(store.size()) - 1; i >= 0; --i) {
        const auto& action = store[static_cast<size_t>(i)];
        if (action.kind != "open_app") {
            continue;
        }
        const auto name = strutil::trim(action.detail);
        if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
        if (static_cast<int>(names.size()) >= limit) {
            break;
        }
    }
    if (names.empty()) {
        return "Я пока ничего не открывал в этой сессии, сэр.";
    }
    if (names.size() == 1) {
        return "Я открывал " + names[0] + ", сэр.";
    }
    std::ostringstream os;
    os << "Я открывал: ";
    for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            os << ", ";
        }
        os << names[i];
    }
    os << ", сэр.";
    return os.str();
}

}  // namespace

void clear_session_memory() {
    actions().clear();
    JLOG_INFO("Память сессии очищена");
}

void record_session_action(const std::string& kind, const std::string& detail, const std::string& user_text,
                           const std::string& response) {
    SessionAction action;
    action.kind = kind.empty() ? "other" : kind;
    action.detail = strutil::trim(detail);
    action.user_text = user_text.substr(0, 200);
    action.response = response.substr(0, 200);
    JLOG_INFO("Сессия: %s — %s", action.kind.c_str(), action.detail.substr(0, 60).c_str());
    push_action(std::move(action));
}

void record_session_exchange(const std::string& user_text, const std::string& response) {
    if (auto inferred = infer_from_exchange(user_text, response)) {
        record_session_action(inferred->first, inferred->second, user_text, response);
    }
}

bool looks_like_session_question(const std::string& text) {
    const auto cleaned = strutil::normalize_text(text);
    if (cleaned.empty()) {
        return false;
    }
    static const char* patterns[] = {
        R"(что\s+ты\s+(мне\s+)?(сейчас\s+)?(открывал|открыл|запускал|запустил|делал|закрывал|закрыл|свернул))",
        R"(что\s+(ты\s+)?(только\s+что|недавно|последн\w*)\s+(делал|открывал|запускал))",
        R"(какие\s+(программы|приложения)\s+ты\s+(открывал|запускал))",
        R"(что\s+было\s+последн)",
        R"(что\s+ты\s+сделал)",
        R"(что\s+делал\s+ты)",
    };
    for (const auto* pattern : patterns) {
        if (std::regex_search(cleaned, std::regex(pattern))) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> try_session_answer(const std::string& text) {
    if (!looks_like_session_question(text)) {
        return std::nullopt;
    }
    const auto cleaned = strutil::normalize_text(text);
    if (std::regex_search(cleaned, std::regex(R"(\b(открывал|открыл|запускал|запустил|программ|приложен)\b)"))) {
        return format_open_apps_for_speech();
    }
    return format_recent_for_speech();
}

std::string get_session_context_for_llm() {
    const auto& store = actions();
    if (store.empty()) {
        return {};
    }
    std::ostringstream os;
    os << "Недавние действия в этой сессии (для вопросов «что ты делал»):\n";
    const int n = std::min(6, static_cast<int>(store.size()));
    for (int i = static_cast<int>(store.size()) - n; i < static_cast<int>(store.size()); ++i) {
        const auto& action = store[static_cast<size_t>(i)];
        os << "- " << label_for(action.kind) << ": "
           << (action.detail.empty() ? action.user_text : action.detail) << '\n';
    }
    os << "На вопросы «что ты открывал/делал» отвечай по этому списку. "
          "Не используй list_audio_sessions для таких вопросов.";
    return os.str();
}

}  // namespace jarbis::core
