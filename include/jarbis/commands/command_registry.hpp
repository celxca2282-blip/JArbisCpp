#pragma once

#include <string>
#include <vector>

namespace jarbis::commands {

std::string build_llm_commands_section();

// Локальные фразы → id команды
struct LocalPhrase {
    std::string command_id;
    std::vector<std::string> phrases;
};

const std::vector<LocalPhrase>& local_phrases();
const std::vector<std::pair<std::vector<std::string>, std::string>>& fuzzy_rules();

// ms-settings суффиксы
std::string settings_target(const std::string& command_id);

// Реплика при открытии настроек/системных URI (как Python SYSTEM_TARGETS)
std::string settings_response(const std::string& command_id);

}  // namespace jarbis::commands
