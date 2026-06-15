#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

std::string close_app_windows(const std::string& query);
std::string minimize_app_windows(const std::string& query);
std::optional<std::string> try_close_local(const std::string& text);
std::optional<std::string> try_minimize_local(const std::string& text);

// Восстановление свёрнутых окон
std::string restore_all_windows();
std::string restore_app_windows(const std::string& query);
std::optional<std::string> try_restore_local(const std::string& text);
bool is_all_windows_query(const std::string& text);

// Изменение размера окна
std::optional<std::string> try_resize_window(const std::string& text);

}  // namespace jarbis::commands
