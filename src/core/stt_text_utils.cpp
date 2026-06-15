#include "jarbis/core/stt_text_utils.hpp"

#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/config.hpp"
#include "jarbis/core/session_memory.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <regex>
#include <cctype>
#include <vector>

namespace jarbis::core {

namespace {

// Убирает только ASCII-пунктуацию, кириллицу в UTF-8 не трогаем
std::string clean_for_match(const std::string& text) {
    auto s = strutil::replace_yo(strutil::to_lower(text));
    for (char& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c) && ch != '%') {
            ch = ' ';
        }
    }
    s = std::regex_replace(s, std::regex(R"(\s+)"), " ");
    return strutil::trim(s);
}

bool has_cyrillic_utf8(const std::string& text) {
    for (size_t i = 0; i + 1 < text.size(); ++i) {
        const unsigned char b = static_cast<unsigned char>(text[i]);
        if (b == 0xD0 || b == 0xD1) {
            return true;
        }
    }
    return false;
}

bool word_looks_russian(const std::string& word) {
    if (word.size() < 4 || !has_cyrillic_utf8(word)) {
        return false;
    }
    return true;
}

bool has_open_verb_extended(const std::string& cleaned) {
    if (std::regex_search(cleaned, std::regex(
            R"(\b(откр|откро|откры|запуст|запуск|крой|крою|кроет|пусти|грой|гроем|гроет|вруби|строи|строй)\w*)"))) {
        return true;
    }
    if (std::regex_search(cleaned, std::regex(R"(\b(включи|включай|включить)\w*\s+(\S+))"))) {
        return true;
    }
    return false;
}

void apply_regex_fixes(std::string& s, const std::vector<std::pair<std::string, std::string>>& fixes) {
    for (const auto& [pattern, replacement] : fixes) {
        s = std::regex_replace(s, std::regex(pattern), replacement);
    }
}

bool launch_intent_impl(const std::string& cleaned) {
    if (cleaned.empty()) {
        return false;
    }
    if (has_open_verb_extended(cleaned)) {
        return true;
    }
    if (commands::matches_known_app_alias(cleaned)) {
        return true;
    }
    const auto normalized = normalize_stt_text(cleaned);
    if (commands::matches_known_app_alias(normalized)) {
        return true;
    }
    auto found = commands::find_app(cleaned);
    return found.entry.has_value() && !found.ambiguous;
}

}  // namespace

std::string normalize_stt_text(const std::string& text) {
    if (text.empty()) {
        return text;
    }
    try {
        auto normalized = strutil::replace_yo(strutil::to_lower(text));

        static const std::vector<std::pair<std::string, std::string>> stt_fixes = {
            {R"(как\s*-\s*то\s+видело)", "как дела"},
            {R"(както\s+видело)", "как дела"},
            {R"(на\s+стройке)", "настройки"},
            {R"(на\s+стройках)", "настройки"},
            {R"(в\s+стройке)", "настройки"},
            {R"(\bстройках\b)", "настройки"},
            {R"(в\s+i\s*fi)", "wifi"},
            {R"(\bвifi\b)", "wifi"},
            {R"(wi\s*fi)", "wifi"},
            {R"(вай\s*fi)", "wifi"},
            {R"(вай\s*фай)", "wifi"},
            {R"(\bблютуз\b)", "bluetooth"},
            {R"(\bблюту\b)", "bluetooth"},
            {R"(\bпейнт\b)", "paint"},
            {R"(\bпаинт\b)", "paint"},
            {R"(\bдеспетчер\b)", "диспетчер"},
            {R"(вечер\s+задач)", "диспетчер задач"},
            {R"(\bcupcut\b)", "capcut"},
            {R"(\bcap cut\b)", "capcut"},
            {R"(троек\s+капкат)", "capcut"},
            {R"(проект\s+cupcut)", "capcut"},
            {R"(проект\s+capcut)", "capcut"},
            {R"(\bкапкат\b)", "capcut"},
            {R"(\bварp\b)", "warp"},
            {R"(\bварп\b)", "warp"},
            {R"(\bwnd\b)", "warp"},
            {R"(\bw\.\s*under\b)", "warp"},
            {R"(\bw\s+under\b)", "warp"},
            {R"(wie[\s-]?модор)", "wemod"},
            {R"(wie\s+модор)", "wemod"},
            {R"(v[\s-]?моды)", "wemod"},
            {R"(v\s+моды)", "wemod"},
            {R"(\bv[\s-]?mod\b)", "wemod"},
            {R"(\bwiemod\b)", "wemod"},
            {R"(\bwunder\b)", "wemod"},
            {R"(\bvmods\b)", "wemod"},
            {R"(\bванн\b)", "vanguard"},
            {R"(\bванд\b)", "vanguard"},
            {R"(\bванны\b)", "vanguard"},
            {R"(\bван[\s-]?др\b)", "vanguard"},
            {R"(\bванда\b)", "vanguard"},
            {R"(троевандр)", "vanguard"},
            {R"(яндекс\.?\s*музык\w*)", "yandex music"},
            {R"(яндекс\s+музык\w*)", "yandex music"},
            {R"(\byandex\s+music\b)", "yandex music"},
            {R"(электроник\s+arts)", "ea"},
            {R"(electronic\s+arts)", "ea"},
            {R"(грой\s+ea\b)", "ea"},
            {R"(\bгвс\b)", "hiddify"},
            {R"(\bгевес\b)", "hiddify"},
            {R"(tag\s+ws)", "hiddify"},
            {R"(\bproxon\b)", "hiddify"},
            {R"(\bвалорант\b)", "valorant"},
        };
        apply_regex_fixes(normalized, stt_fixes);

        if (std::regex_search(normalized, std::regex(R"(командн)")) &&
            std::regex_search(normalized, std::regex(R"(строк)"))) {
            normalized = std::regex_replace(normalized, std::regex(R"(командн\w*.*?\s*строк\w*)"),
                                            "командная строка");
        }
        if (std::regex_search(normalized, std::regex(R"(уведомлен)"))) {
            normalized = std::regex_replace(normalized, std::regex(R"(уведомлен\w*)"), "уведомления");
        }
        if (std::regex_search(normalized, std::regex(R"(устранен)")) &&
            std::regex_search(normalized, std::regex(R"(неполад)"))) {
            normalized = std::regex_replace(normalized, std::regex(R"(устранен\w*.*неполад\w*)"),
                                            "устранение неполадок");
        }

        normalized = std::regex_replace(normalized, std::regex(R"(\s+)"), " ");
        return strutil::trim(normalized);
    } catch (const std::exception& e) {
        JLOG_ERROR("normalize_stt_text: %s", e.what());
        return strutil::normalize_text(text);
    }
}

bool is_prompt_hallucination(const std::string& text) {
    try {
        if (text.empty()) {
            return false;
        }
        const auto cleaned = clean_for_match(text);
        if (has_open_verb_extended(cleaned)) {
            return false;
        }
        static const char* keywords[] = {
            "настройки", "калькулятор", "bluetooth", "wifi", "проводник", "блокнот",
            "paint", "уведомления", "неполадок", "диспетчер",
        };
        int matched = 0;
        for (const auto* kw : keywords) {
            if (cleaned.find(kw) != std::string::npos) {
                ++matched;
            }
        }
        return matched >= 2;
    } catch (const std::exception& e) {
        JLOG_ERROR("is_prompt_hallucination: %s", e.what());
        return false;
    }
}

bool is_garbage_stt(const std::string& text, const std::optional<std::string>& fuzzy_command) {
    try {
        if (text.empty()) {
            return true;
        }
        const auto cleaned = clean_for_match(text);
        if (cleaned.empty()) {
            return true;
        }
        if (has_open_verb_extended(cleaned) || fuzzy_command || launch_intent_impl(cleaned)) {
            return false;
        }
        static const char* markers[] = {
            "откр", "запуст", "крой", "настрой", "стройк", "погод", "пауз", "плей", "блокир",
            "стоп", "выход", "браузер", "громк", "включ", "выключ", "привет", "как дела",
            "время", "памят", "запомни", "меня зовут", "я люблю", "джарвис", "jarvis",
            "который час", "сколько времени", "wemod", "warp", "capcut", "spotify", "steam",
            "yandex", "дискорд", "discord", "стим",
        };
        for (const auto* m : markers) {
            if (cleaned.find(m) != std::string::npos) {
                return false;
            }
        }
        const auto words = strutil::split_words(cleaned);
        if (words.size() < 2) {
            return false;
        }
        int russian_like = 0;
        for (const auto& word : words) {
            if (word_looks_russian(word)) {
                ++russian_like;
            }
        }
        return russian_like == 0;
    } catch (const std::exception& e) {
        JLOG_ERROR("is_garbage_stt: %s", e.what());
        return false;
    }
}

bool looks_like_launch_intent(const std::string& text) {
    return launch_intent_impl(clean_for_match(text));
}

bool is_launch_intent(const std::string& text) {
    if (has_close_verb(text) || has_minimize_verb(text)) {
        return false;
    }
    if (looks_like_session_question(text)) {
        return false;
    }
    const auto cleaned = clean_for_match(text);
    if (has_open_verb_extended(cleaned)) {
        return true;
    }
    return launch_intent_impl(cleaned);
}

bool has_close_verb(const std::string& text) {
    const auto cleaned = clean_for_match(text);
    if (std::regex_search(cleaned, std::regex(R"(\b(закрой|закрыть|закрою|закрывай|заверши|завершить)\w*)"))) {
        return true;
    }
    return std::regex_search(
        cleaned,
        std::regex(R"(\b(выключи|убери)\w*\s+(приложение|программу|игру|окно|браузер|сайт|вкладку)\b)"));
}

bool has_minimize_verb(const std::string& text) {
    const auto cleaned = clean_for_match(text);
    return std::regex_search(cleaned, std::regex(R"(\b(сверни|свернуть|минимизируй|минимизировать|спрячь)\w*)"));
}

bool is_confidence_acceptable(float avg_logprob) {
    const float effective =
        config().stt_low_confidence_threshold - config().stt_low_confidence_margin;
    return avg_logprob >= effective;
}

bool is_unreliable_stt(const std::string& text, std::optional<float> avg_logprob) {
    if (is_prompt_hallucination(text)) {
        JLOG_WARN("STT отклонён: галлюцинация prompt");
        return true;
    }
    if (is_garbage_stt(text)) {
        JLOG_WARN("STT отклонён: бессмысленный текст");
        return true;
    }
    if (avg_logprob.has_value() && !is_confidence_acceptable(*avg_logprob)) {
        JLOG_WARN("STT отклонён: низкая уверенность (%.3f)", *avg_logprob);
        return true;
    }
    return false;
}

}  // namespace jarbis::core
