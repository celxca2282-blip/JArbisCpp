#pragma once

#include <optional>
#include <string>

namespace jarbis::commands {

extern const char* NEEDS_LOCK_CONFIRMATION;

bool is_control_action(const std::string& action_name);

std::optional<std::string> try_local_command(const std::string& text);
std::string execute_command(const std::string& command_id);
std::string open_app_by_query(const std::string& query, const std::string& stt_text = {});
std::string open_app_from_stt_text(const std::string& text);
std::string lock_workstation();

}  // namespace jarbis::commands
