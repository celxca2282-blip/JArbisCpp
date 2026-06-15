#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

// Открывает URL в браузере по умолчанию
std::string open_url_in_browser(const std::string& url);

// Поиск в Google
std::string open_web_search(const std::string& query);

// Локальная команда: сайт / поиск / «открой ютуб»
std::optional<std::string> try_open_site_or_search(const std::string& text);

}  // namespace jarbis::commands
