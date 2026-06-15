#include "jarbis/commands/scenario_runner.hpp"

#include <windows.h>
#include <shellapi.h>

#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/commands/commands_module.hpp"
#include "jarbis/commands/scenario_store.hpp"
#include "jarbis/commands/user_apps_store.hpp"
#include "jarbis/core/event_bus.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/win_exec.hpp"

#include <chrono>
#include <filesystem>
#include <thread>

namespace jarbis::commands {

namespace {

void sleep_sec(double sec) {
    if (sec > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(sec * 1000)));
    }
}

std::pair<bool, std::string> run_step(const ScenarioStep& step) {
    try {
        if (step.type == "delay") {
            sleep_sec(step.delay_sec);
            return {true, "Пауза " + std::to_string(step.delay_sec) + " сек."};
        }
        if (step.type == "url") {
            if (step.url.empty()) {
                return {false, "Пустой URL"};
            }
            win::open_url(step.url);
            return {true, "Открыт URL: " + step.url};
        }
        if (step.type == "app_index") {
            auto found = find_app(step.query);
            if (found.ambiguous) {
                return {false, "Неоднозначное приложение"};
            }
            if (found.entry) {
                return {true, launch_app(*found.entry)};
            }
            return {false, "Приложение «" + step.query + "» не найдено"};
        }
        if (step.type == "command") {
            const auto msg = execute_command(step.command_id);
            if (msg.find("Не удалось") != std::string::npos) {
                return {false, msg};
            }
            return {true, msg};
        }
        if (step.type == "exe") {
            if (!std::filesystem::exists(step.path)) {
                return {false, "EXE не найден: " + step.path};
            }
            const int len = MultiByteToWideChar(CP_UTF8, 0, step.path.c_str(), -1, nullptr, 0);
            std::wstring wpath(len - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, step.path.c_str(), -1, wpath.data(), len);
            std::wstring wargs;
            if (!step.args.empty()) {
                const int alen = MultiByteToWideChar(CP_UTF8, 0, step.args.c_str(), -1, nullptr, 0);
                wargs.assign(alen - 1, L'\0');
                MultiByteToWideChar(CP_UTF8, 0, step.args.c_str(), -1, wargs.data(), alen);
            }
            const HINSTANCE r = ShellExecuteW(nullptr, L"open", wpath.c_str(),
                                              wargs.empty() ? nullptr : wargs.c_str(), nullptr,
                                              SW_SHOWNORMAL);
            if (reinterpret_cast<intptr_t>(r) <= 32) {
                return {false, "Не удалось запустить " + step.path};
            }
            return {true, "Запущен " + step.path};
        }
        if (step.type == "user_app") {
            auto app = get_user_app_by_id(step.user_app_id);
            if (!app) {
                return {false, "Пользовательское приложение не найдено"};
            }
            return {true, launch_user_app(*app)};
        }
        return {false, "Неизвестный тип шага: " + step.type};
    } catch (const std::exception& e) {
        return {false, e.what()};
    }
}

}  // namespace

std::string run_scenario(const std::string& scenario_id) {
    auto scenario = find_scenario_by_id_or_legacy(scenario_id);
    if (!scenario) {
        return "Сценарий «" + scenario_id + "» не найден, сэр.";
    }
    if (!scenario->enabled) {
        return "Сценарий «" + scenario->name + "» отключён, сэр.";
    }

    JLOG_INFO("Запуск сценария: %s (%zu шагов)", scenario->name.c_str(), scenario->steps.size());
    std::vector<std::string> errors;

    for (size_t i = 0; i < scenario->steps.size(); ++i) {
        const auto& step = scenario->steps[i];
        core::Event ev;
        ev.type = core::EventType::ScenarioStepStarted;
        ev.scenario_id = scenario->id;
        ev.scenario_name = scenario->name;
        ev.step_index = static_cast<int>(i + 1);
        ev.step_total = static_cast<int>(scenario->steps.size());
        ev.text = scenario->name + " шаг " + std::to_string(i + 1) + "/" +
                  std::to_string(scenario->steps.size());
        core::EventBus::instance().publish(std::move(ev));

        auto [ok, msg] = run_step(step);
        JLOG_INFO("Сценарий «%s» шаг %zu/%zu: %s — %s", scenario->name.c_str(), i + 1,
                  scenario->steps.size(), ok ? "OK" : "FAIL", msg.c_str());
        if (!ok) {
            errors.push_back(msg);
            if (scenario->stop_on_error) {
                break;
            }
        }
        if (step.delay_sec > 0 && step.type != "delay") {
            sleep_sec(step.delay_sec);
        }
    }

    core::Event done;
    done.type = core::EventType::ScenarioCompleted;
    done.scenario_id = scenario->id;
    done.scenario_name = scenario->name;
    done.scenario_success = errors.empty();
    done.text = scenario->name;
    core::EventBus::instance().publish(std::move(done));

    if (!errors.empty()) {
        return "Сценарий «" + scenario->name + "» завершён с ошибками, сэр.";
    }
    return "Сценарий «" + scenario->name + "» выполнен. Всё готово, сэр.";
}

}  // namespace jarbis::commands
