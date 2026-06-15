#include "jarbis/commands/confirmations.hpp"

#include "jarbis/util/string_utils.hpp"

namespace jarbis::commands {

std::optional<bool> parse_confirmation(const std::string& text) {
    const auto words = strutil::split_words(strutil::normalize_text(text));
    if (words.empty()) {
        return std::nullopt;
    }
    static const char* yes_words[] = {"да", "подтверждаю", "давай", "вали"};
    static const char* no_words[] = {"нет", "отмена"};
    for (const auto& w : words) {
        for (const auto* y : yes_words) {
            if (w == y) {
                return true;
            }
        }
        for (const auto* n : no_words) {
            if (w == n) {
                return false;
            }
        }
    }
    return std::nullopt;
}

}  // namespace jarbis::commands
