#include "jarbis/core/core_server.hpp"

#include "jarbis/config.hpp"
#include "jarbis/core/event_bus.hpp"
#include "jarbis/core/gui_engine.hpp"
#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/util/logger.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#pragma comment(lib, "ws2_32.lib")

namespace jarbis::core {

namespace {

std::mutex g_send_mutex;
SOCKET g_client = INVALID_SOCKET;
std::atomic<bool> g_running{true};

std::string event_name(EventType type) {
    switch (type) {
        case EventType::StatusChanged:
            return "status_changed";
        case EventType::SttRaw:
            return "stt_raw";
        case EventType::SttNormalized:
            return "stt_normalized";
        case EventType::Response:
            return "response";
        case EventType::Error:
            return "error";
        case EventType::LogLine:
            return "log_line";
        case EventType::MicLevel:
            return "mic_level";
        case EventType::EngineStarted:
            return "engine_started";
        case EventType::EngineStopped:
            return "engine_stopped";
        case EventType::ScenarioStepStarted:
            return "scenario_step_started";
        case EventType::ScenarioCompleted:
            return "scenario_completed";
        default:
            return "log_line";
    }
}

// Отправляет одну JSON-строку клиенту (Python GUI)
bool send_line(const std::string& line) {
    if (g_client == INVALID_SOCKET) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_send_mutex);
    const std::string payload = line + "\n";
    const char* data = payload.c_str();
    size_t sent_total = 0;
    while (sent_total < payload.size()) {
        const int sent = send(g_client, data + sent_total, static_cast<int>(payload.size() - sent_total), 0);
        if (sent <= 0) {
            return false;
        }
        sent_total += static_cast<size_t>(sent);
    }
    return true;
}

void send_event_json(const Event& ev) {
    try {
        nlohmann::json msg;
        msg["type"] = "event";
        msg["event"] = event_name(ev.type);
        nlohmann::json data;
        data["status"] = status_to_string(ev.status);
        data["level"] = ev.level;
        data["text"] = ev.text;
        data["message"] = ev.text;
        if (ev.step_index > 0) {
            data["step_index"] = ev.step_index;
            data["step_total"] = ev.step_total;
        }
        if (!ev.scenario_id.empty()) {
            data["scenario_id"] = ev.scenario_id;
        }
        if (!ev.scenario_name.empty()) {
            data["scenario_name"] = ev.scenario_name;
        }
        if (ev.type == EventType::ScenarioCompleted) {
            data["success"] = ev.scenario_success;
        }
        msg["data"] = std::move(data);
        send_line(msg.dump());
    } catch (const std::exception& e) {
        JLOG_ERROR("send_event_json: %s", e.what());
    }
}

void event_pump_thread() {
    while (g_running) {
        const auto events = EventBus::instance().poll_all();
        for (const auto& ev : events) {
            send_event_json(ev);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
}

nlohmann::json handle_rpc(GuiEngine& engine, const nlohmann::json& req) {
    nlohmann::json resp;
    resp["type"] = "resp";
    resp["id"] = req.value("id", 0);

    try {
        const std::string method = req.value("method", "");
        const auto& params = req.contains("params") ? req["params"] : nlohmann::json::object();

        if (method == "ping") {
            const auto& c = config();
            resp["result"] = {{"version", c.version},
                              {"backend", "cpp"},
                              {"data_dir", c.data_dir.string()},
                              {"python_root", c.python_jarbis_root.string()},
                              {"user_apps_path", c.user_apps_path.string()},
                              {"scenarios_path", c.scenarios_path.string()},
                              {"apps_index_path", c.apps_index_path.string()}};
        } else if (method == "start") {
            engine.start();
            resp["result"] = {{"ok", true}};
        } else if (method == "stop") {
            // Ответ сразу — stop() может ждать завершения потока микрофона
            resp["result"] = {{"ok", true}};
            std::thread([&engine]() { engine.stop(); }).detach();
        } else if (method == "submit_text") {
            const std::string text = params.value("text", "");
            engine.submit_text(text);
            resp["result"] = {{"ok", true}};
        } else if (method == "get_state") {
            const auto snap = engine.snapshot();
            resp["result"] = {
                {"status", status_to_string(snap.status)},
                {"mic_level", snap.mic_level},
                {"last_stt_raw", snap.last_stt_raw},
                {"last_stt_normalized", snap.last_stt_normalized},
                {"last_response", snap.last_response},
                {"is_running", engine.is_running()},
                {"tts_muted", engine.tts_muted()},
                {"event_log", snap.event_log},
            };
        } else if (method == "set_mute") {
            engine.set_tts_muted(params.value("muted", false));
            resp["result"] = {{"ok", true}};
        } else if (method == "reload_runtime") {
            const bool reload_stt = params.value("reload_stt", true);
            const bool reload_tts = params.value("reload_tts", true);
            engine.reload_runtime(reload_stt, reload_tts);
            resp["result"] = {{"ok", true}};
        } else if (method == "reload_app_index") {
            const bool delete_index = params.value("delete", false);
            if (delete_index) {
                const auto [ok, msg] = jarbis::commands::delete_app_index();
                resp["result"] = {{"ok", ok}, {"message", msg}, {"count", 0}};
            } else {
                const bool force = params.value("force_rescan", true);
                const auto entries = jarbis::commands::load_or_build_index(force);
                resp["result"] = {{"ok", true}, {"count", entries.size()}};
            }
        } else if (method == "run_scenario") {
            const std::string scenario_id = params.value("scenario_id", "");
            const std::string text = engine.run_scenario(scenario_id);
            resp["result"] = {{"text", text}};
        } else if (method == "mic_test") {
            // Синхронный тест — GUI ждёт ответ
            struct Done {
                std::mutex m;
                std::condition_variable cv;
                std::string text;
                bool ready = false;
            };
            auto done = std::make_shared<Done>();
            engine.request_mic_test([done](const std::string& result) {
                {
                    std::lock_guard<std::mutex> lock(done->m);
                    done->text = result;
                    done->ready = true;
                }
                done->cv.notify_one();
            });
            std::unique_lock<std::mutex> lock(done->m);
            done->cv.wait_for(lock, std::chrono::seconds(30), [&] { return done->ready; });
            resp["result"] = {{"text", done->text.empty() ? "Таймаут теста микрофона." : done->text}};
        } else if (method == "shutdown") {
            engine.stop();
            g_running = false;
            resp["result"] = {{"ok", true}};
        } else {
            resp["error"] = "unknown method: " + method;
        }
    } catch (const std::exception& e) {
        resp["error"] = e.what();
    }
    return resp;
}

void client_thread(SOCKET client, GuiEngine& engine) {
    g_client = client;
    std::string buffer;
    char chunk[4096];
    while (g_running) {
        const int n = recv(client, chunk, sizeof(chunk) - 1, 0);
        if (n <= 0) {
            break;
        }
        chunk[n] = '\0';
        buffer += chunk;
        size_t pos = 0;
        while ((pos = buffer.find('\n')) != std::string::npos) {
            const std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            if (line.empty()) {
                continue;
            }
            try {
                const auto req = nlohmann::json::parse(line);
                const auto resp = handle_rpc(engine, req);
                send_line(resp.dump());
                if (req.value("method", "") == "shutdown") {
                    return;
                }
            } catch (const std::exception& e) {
                nlohmann::json err;
                err["type"] = "resp";
                err["error"] = e.what();
                send_line(err.dump());
            }
        }
    }
    g_client = INVALID_SOCKET;
    closesocket(client);
}

}  // namespace

int run_core_server(int port) {
    try {
        jarbis::ensure_data_dirs();
        JLOG_INFO("JArbis core-server v%s port=%d", config().version.c_str(), port);

        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            JLOG_ERROR("WSAStartup failed");
            return 1;
        }

        SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listen_sock == INVALID_SOCKET) {
            WSACleanup();
            return 1;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        addr.sin_port = htons(static_cast<u_short>(port));

        int yes = 1;
        setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

        if (bind(listen_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            closesocket(listen_sock);
            WSACleanup();
            JLOG_ERROR("bind failed on port %d", port);
            return 1;
        }
        listen(listen_sock, 1);

        GuiEngine engine;
        std::thread pump(event_pump_thread);

        JLOG_INFO("Core-server слушает 127.0.0.1:%d", port);
        while (g_running) {
            SOCKET client = accept(listen_sock, nullptr, nullptr);
            if (client == INVALID_SOCKET) {
                continue;
            }
            client_thread(client, engine);
        }

        engine.stop();
        g_running = false;
        if (pump.joinable()) {
            pump.join();
        }
        closesocket(listen_sock);
        WSACleanup();
        return 0;
    } catch (const std::exception& e) {
        JLOG_ERROR("run_core_server: %s", e.what());
        return 1;
    }
}

}  // namespace jarbis::core
