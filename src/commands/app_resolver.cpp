#include "jarbis/commands/app_scanner.hpp"

#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/win_exec.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <regex>
#include <vector>

namespace jarbis::commands {

namespace {

const std::map<std::string, std::string, std::greater<>>& query_aliases() {
    static const std::map<std::string, std::string, std::greater<>> aliases = {
        {"яндекс музыку", "yandex music"}, {"яндекс музыка", "yandex music"},
        {"yandex music", "yandex music"},   {"дискорд", "discord"},
        {"стим", "steam"},                {"телеграм", "telegram"},
        {"телеграмм", "telegram"},          {"телега", "telegram"},
        {"хром", "chrome"},                 {"файрфокс", "firefox"},
        {"спотифай", "spotify"},            {"ванда", "riot client"},
        {"vanguard", "riot client"},        {"вандр", "riot client"},
        {"riot", "riot client"},            {"магазин microsoft", "microsoft store"},
        {"магазин", "microsoft store"},     {"microsoft store", "microsoft store"},
        {"cupcut", "capcut"},               {"cap cut", "capcut"},
        {"capcut", "capcut"},               {"курсор", "cursor"},
        {"valorant", "valorant"},           {"валорант", "valorant"},
        {"warp", "cloudflare one client"},  {"варп", "cloudflare one client"},
        {"wemod", "wemod"},                 {"obs", "obs studio"},
        {"абс", "obs studio"},
    };
    return aliases;
}

const std::map<std::string, std::pair<std::string, std::string>, std::greater<>>& known_protocols() {
    static const std::map<std::string, std::pair<std::string, std::string>, std::greater<>> protos = {
        {"microsoft store", {"ms-windows-store:", "Microsoft Store"}},
        {"store", {"ms-windows-store:", "Microsoft Store"}},
        {"магазин", {"ms-windows-store:", "Microsoft Store"}},
        {"xbox", {"xbox:", "Xbox"}},
        {"кино и тв", {"ms-windows-store://pdp/?ProductId=9WZDNCRFJ3TJ", "Кино и ТВ"}},
        {"кино тв", {"ms-windows-store://pdp/?ProductId=9WZDNCRFJ3TJ", "Кино и ТВ"}},
        {"movies tv", {"ms-windows-store://pdp/?ProductId=9WZDNCRFJ3TJ", "Кино и ТВ"}},
    };
    return protos;
}

const std::map<std::string, std::pair<std::string, std::string>, std::greater<>>& known_uwp() {
    static const std::map<std::string, std::pair<std::string, std::string>, std::greater<>> uwp = {
        {"yandex music",
         {R"(shell:AppsFolder\A025C540.Yandex.Music_vfvw9svesycw6!App)", "Yandex Music"}},
    };
    return uwp;
}

const char* vanguard_markers[] = {
    "vanguard", "ванда", "вандр", "ванны", "ван-др", "ванн", "ванд", "троевандр",
};

bool contains_any(const std::string& hay, const char* markers[], size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (hay.find(markers[i]) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> resolve_query_variants(const std::string& query) {
    std::vector<std::string> variants;
    auto add = [&](const std::string& v) {
        if (!v.empty() && std::find(variants.begin(), variants.end(), v) == variants.end()) {
            variants.push_back(v);
        }
    };
    add(strutil::trim(query));
    const auto normalized = normalize_app_query(query);
    add(normalized);
    for (const auto& [key, value] : query_aliases()) {
        for (const auto& cand : variants) {
            if (cand == key || cand.find(key) != std::string::npos) {
                add(value);
            }
        }
    }
    return variants;
}

std::optional<std::string> try_launch_protocol(const std::string& query) {
    for (const auto& candidate : resolve_query_variants(query)) {
        for (const auto& [key, proto] : known_protocols()) {
            if (candidate == key || candidate.find(key) != std::string::npos) {
                if (win::shell_open(std::wstring(proto.first.begin(), proto.first.end()))) {
                    return "Открываю " + proto.second + ", сэр.";
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> try_launch_uwp(const std::string& query) {
    for (const auto& candidate : resolve_query_variants(query)) {
        for (const auto& [key, uwp] : known_uwp()) {
            if (candidate == key || candidate.find(key) != std::string::npos) {
                if (win::shell_open(std::wstring(uwp.first.begin(), uwp.first.end()))) {
                    return "Открываю " + uwp.second + ", сэр.";
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> try_resolve_vanguard(const std::string& query, const std::string& original) {
    const auto check = [&](const std::string& text) {
        const auto norm = strutil::normalize_text(text);
        return contains_any(norm, vanguard_markers, sizeof(vanguard_markers) / sizeof(vanguard_markers[0]));
    };
    if (!check(query) && !check(original)) {
        return std::nullopt;
    }
    auto found = find_app("riot client");
    if (found.ambiguous) {
        return std::string("Уточните, какое приложение открыть, сэр.");
    }
    if (found.entry) {
        return launch_app(*found.entry);
    }
    return std::string("Riot Client не установлен, сэр.");
}

}  // namespace

std::string normalize_app_query(const std::string& query) {
    auto s = strutil::replace_yo(strutil::to_lower(query));
    static const char* strip_words[] = {
        "открой", "открою", "открыть", "запусти", "запуск", "запустить", "крой", "пусти",
        "вруби", "включи", "включай", "включить", "jarvis", "джарвис", "программу", "приложение",
    };
    for (const auto* w : strip_words) {
        size_t pos = 0;
        while ((pos = s.find(w, pos)) != std::string::npos) {
            s.replace(pos, strlen(w), " ");
            pos += 1;
        }
    }
    for (char& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c)) {
            ch = ' ';
        }
    }
    s = std::regex_replace(s, std::regex(R"(\s+)"), " ");
    return strutil::trim(s);
}

std::vector<std::string> extract_app_tokens(const std::string& query, const std::string& original_query) {
    std::vector<std::string> tokens;
    const auto norm = normalize_app_query(query);
    const auto orig = normalize_app_query(original_query.empty() ? query : original_query);
    if (!orig.empty()) {
        tokens.push_back(orig);
    }
    if (!norm.empty() && norm != orig) {
        tokens.push_back(norm);
    }
    const auto words = strutil::split_words(norm);
    if (!words.empty()) {
        if (words.size() >= 2) {
            tokens.push_back(words[words.size() - 2] + " " + words[words.size() - 1]);
        }
        tokens.push_back(words.back());
    }
    return tokens;
}

LaunchAppResult resolve_and_launch_app(const std::string& query, const std::string& original_query) {
    LaunchAppResult result;
    const std::string original = original_query.empty() ? query : original_query;

    if (auto vg = try_resolve_vanguard(query, original)) {
        result.message = *vg;
        return result;
    }
    if (auto proto = try_launch_protocol(query)) {
        result.message = *proto;
        return result;
    }
    if (auto uwp = try_launch_uwp(query)) {
        result.message = *uwp;
        return result;
    }

    for (const auto& token : extract_app_tokens(query, original)) {
        for (const auto& variant : resolve_query_variants(token)) {
            auto found = find_app(variant);
            if (found.ambiguous) {
                result.ambiguous = true;
                result.message = "Уточните, какое приложение открыть, сэр.";
                return result;
            }
            if (found.entry) {
                result.message = launch_app(*found.entry);
                return result;
            }
        }
    }

    return result;
}

}  // namespace jarbis::commands
