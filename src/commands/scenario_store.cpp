#include "jarbis/commands/scenario_store.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/util/string_utils.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <objbase.h>

#pragma comment(lib, "ole32.lib")

namespace jarbis::commands {

namespace {

std::string norm_trigger(const std::string& t) {
    return strutil::normalize_text(t);
}

float trigger_score(const std::string& spoken, const std::string& trigger) {
    if (spoken == trigger) {
        return 1.0f;
    }
    if (spoken.find(trigger) != std::string::npos || trigger.find(spoken) != std::string::npos) {
        return 0.9f;
    }
    return 0.0f;
}

ScenarioStep parse_step(const nlohmann::json& j) {
    ScenarioStep s;
    s.type = j.value("type", "delay");
    s.path = j.value("path", "");
    s.args = j.value("args", "");
    s.url = j.value("url", "");
    s.query = j.value("query", "");
    s.command_id = j.value("command_id", "");
    s.user_app_id = j.value("user_app_id", "");
    s.delay_sec = j.value("delay_sec", 0.0);
    return s;
}

Scenario parse_scenario(const nlohmann::json& j) {
    Scenario sc;
    sc.id = j.value("id", "");
    sc.name = j.value("name", "");
    sc.description = j.value("description", "");
    sc.enabled = j.value("enabled", true);
    sc.stop_on_error = j.value("stop_on_error", false);
    if (j.contains("voice_triggers")) {
        for (const auto& t : j["voice_triggers"]) {
            sc.voice_triggers.push_back(t.get<std::string>());
        }
    }
    if (j.contains("steps")) {
        for (const auto& st : j["steps"]) {
            sc.steps.push_back(parse_step(st));
        }
    }
    return sc;
}

nlohmann::json step_to_json(const ScenarioStep& s) {
    nlohmann::json j;
    j["type"] = s.type;
    if (!s.path.empty()) {
        j["path"] = s.path;
    }
    if (!s.args.empty()) {
        j["args"] = s.args;
    }
    if (!s.url.empty()) {
        j["url"] = s.url;
    }
    if (!s.query.empty()) {
        j["query"] = s.query;
    }
    if (!s.command_id.empty()) {
        j["command_id"] = s.command_id;
    }
    if (!s.user_app_id.empty()) {
        j["user_app_id"] = s.user_app_id;
    }
    if (s.delay_sec > 0) {
        j["delay_sec"] = s.delay_sec;
    }
    return j;
}

nlohmann::json scenario_to_json(const Scenario& sc) {
    nlohmann::json j;
    j["id"] = sc.id;
    j["name"] = sc.name;
    j["description"] = sc.description;
    j["voice_triggers"] = sc.voice_triggers;
    j["enabled"] = sc.enabled;
    j["stop_on_error"] = sc.stop_on_error;
    nlohmann::json steps = nlohmann::json::array();
    for (const auto& st : sc.steps) {
        steps.push_back(step_to_json(st));
    }
    j["steps"] = steps;
    return j;
}

std::string new_scenario_uuid() {
    GUID g{};
    if (CoCreateGuid(&g) != S_OK) {
        return "sc-" + std::to_string(GetTickCount64());
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             static_cast<unsigned long>(g.Data1), g.Data2, g.Data3, g.Data4[0], g.Data4[1],
             g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}

// Встроенный preset «Начать работу»
Scenario default_start_work_scenario() {
    Scenario sc;
    sc.id = "preset-start-work";
    sc.name = "Начать работу";
    sc.description = "Рабочее пространство: настройки, сайты";
    sc.voice_triggers = {"начать работу", "рабочий режим", "start work"};
    sc.enabled = true;
    sc.stop_on_error = false;
    ScenarioStep s1;
    s1.type = "command";
    s1.command_id = "open_settings";
    sc.steps.push_back(s1);
    ScenarioStep s2;
    s2.type = "url";
    s2.url = "https://www.youtube.com";
    s2.delay_sec = 1.0;
    sc.steps.push_back(s2);
    ScenarioStep s3;
    s3.type = "url";
    s3.url = "https://mail.google.com";
    s3.delay_sec = 1.0;
    sc.steps.push_back(s3);
    ScenarioStep s4;
    s4.type = "url";
    s4.url = "https://funpay.com";
    sc.steps.push_back(s4);
    return sc;
}

}  // namespace

void ensure_scenarios_file() {
    try {
        ensure_data_dirs();
        if (!std::filesystem::exists(config().scenarios_path)) {
            save_scenarios({default_start_work_scenario()});
            JLOG_INFO("Создан scenarios.json с preset «Начать работу»");
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("ensure_scenarios_file: %s", e.what());
    }
}

// Читает scenarios.json без побочных эффектов (без рекурсии через load_scenarios)
std::vector<Scenario> load_scenarios_from_disk() {
    std::vector<Scenario> list;
    try {
        const auto path = config().scenarios_path;
        if (!std::filesystem::exists(path)) {
            return list;
        }
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        for (const auto& item : j.value("scenarios", nlohmann::json::array())) {
            list.push_back(parse_scenario(item));
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("load_scenarios_from_disk: %s", e.what());
    }
    return list;
}

void ensure_start_work_preset() {
    try {
        ensure_scenarios_file();
        auto scenarios = load_scenarios_from_disk();
        for (const auto& sc : scenarios) {
            if (sc.id == "preset-start-work") {
                return;
            }
        }
        scenarios.insert(scenarios.begin(), default_start_work_scenario());
        save_scenarios(scenarios);
        JLOG_INFO("Добавлен preset «Начать работу»");
    } catch (const std::exception& e) {
        JLOG_ERROR("ensure_start_work_preset: %s", e.what());
    }
}

std::vector<Scenario> load_scenarios() {
    std::vector<Scenario> list;
    try {
        ensure_start_work_preset();
        list = load_scenarios_from_disk();
    } catch (const std::exception& e) {
        JLOG_ERROR("load_scenarios: %s", e.what());
    }
    return list;
}

bool save_scenarios(const std::vector<Scenario>& scenarios) {
    try {
        ensure_data_dirs();
        nlohmann::json payload;
        payload["version"] = 1;
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& sc : scenarios) {
            arr.push_back(scenario_to_json(sc));
        }
        payload["scenarios"] = arr;
        std::ofstream out(config().scenarios_path);
        out << payload.dump(2);
        JLOG_INFO("Сохранено scenarios (%zu)", scenarios.size());
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("save_scenarios: %s", e.what());
        return false;
    }
}

std::pair<std::optional<Scenario>, std::string> update_scenario(const Scenario& scenario) {
    if (scenario.id.empty()) {
        return {std::nullopt, "Пустой id сценария"};
    }
    if (scenario.name.empty()) {
        return {std::nullopt, "Укажите название"};
    }
    if (scenario.voice_triggers.empty()) {
        return {std::nullopt, "Добавьте триггеры"};
    }
    auto scenarios = load_scenarios();
    bool found = false;
    for (auto& sc : scenarios) {
        if (sc.id == scenario.id) {
            sc = scenario;
            found = true;
            break;
        }
    }
    if (!found) {
        return {std::nullopt, "Сценарий не найден"};
    }
    if (!save_scenarios(scenarios)) {
        return {std::nullopt, "Не удалось сохранить"};
    }
    return {scenario, ""};
}

std::pair<std::optional<Scenario>, std::string> add_scenario(const Scenario& scenario) {
    Scenario sc = scenario;
    if (sc.id.empty()) {
        sc.id = new_scenario_uuid();
    }
    if (sc.name.empty()) {
        return {std::nullopt, "Укажите название"};
    }
    auto scenarios = load_scenarios();
    scenarios.push_back(sc);
    if (!save_scenarios(scenarios)) {
        return {std::nullopt, "Не удалось сохранить"};
    }
    return {sc, ""};
}

bool delete_scenario(const std::string& scenario_id) {
    auto scenarios = load_scenarios();
    const auto old = scenarios.size();
    scenarios.erase(
        std::remove_if(scenarios.begin(), scenarios.end(),
                       [&](const Scenario& s) { return s.id == scenario_id; }),
        scenarios.end());
    if (scenarios.size() == old) {
        return false;
    }
    return save_scenarios(scenarios);
}

std::optional<Scenario> get_scenario_by_id(const std::string& id) {
    for (const auto& s : load_scenarios()) {
        if (s.id == id) {
            return s;
        }
    }
    return std::nullopt;
}

std::optional<Scenario> find_scenario_by_voice(const std::string& text) {
    const auto norm = norm_trigger(text);
    if (norm.empty()) {
        return std::nullopt;
    }
    float best_score = 0.0f;
    std::optional<Scenario> best;
    for (const auto& sc : load_scenarios()) {
        if (!sc.enabled) {
            continue;
        }
        for (const auto& tr : sc.voice_triggers) {
            const float sc_score = trigger_score(norm, norm_trigger(tr));
            if (sc_score > best_score) {
                best_score = sc_score;
                best = sc;
            }
        }
    }
    if (best && best_score >= 0.82f) {
        return best;
    }
    return std::nullopt;
}

std::optional<Scenario> find_scenario_by_id_or_legacy(const std::string& name) {
    const auto norm = norm_trigger(name);
    for (const auto& sc : load_scenarios()) {
        if (sc.id == name || norm_trigger(sc.name) == norm) {
            return sc;
        }
    }
    if (norm == "start_work" || norm == "начать работу") {
        return get_scenario_by_id("preset-start-work");
    }
    return std::nullopt;
}

}  // namespace jarbis::commands
