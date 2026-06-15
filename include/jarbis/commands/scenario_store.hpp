#pragma once

#include <optional>
#include <string>
#include <vector>

namespace jarbis::commands {

struct ScenarioStep {
    std::string type;
    std::string path;
    std::string args;
    std::string url;
    std::string query;
    std::string command_id;
    std::string user_app_id;
    double delay_sec = 0.0;
};

struct Scenario {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> voice_triggers;
    bool enabled = true;
    std::vector<ScenarioStep> steps;
    bool stop_on_error = false;
};

std::vector<Scenario> load_scenarios();
bool save_scenarios(const std::vector<Scenario>& scenarios);

std::pair<std::optional<Scenario>, std::string> update_scenario(const Scenario& scenario);
std::pair<std::optional<Scenario>, std::string> add_scenario(const Scenario& scenario);
bool delete_scenario(const std::string& scenario_id);

std::optional<Scenario> find_scenario_by_voice(const std::string& text);
std::optional<Scenario> get_scenario_by_id(const std::string& id);
std::optional<Scenario> find_scenario_by_id_or_legacy(const std::string& name);

void ensure_scenarios_file();

}  // namespace jarbis::commands
