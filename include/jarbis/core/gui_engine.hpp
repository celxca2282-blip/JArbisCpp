#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace jarbis::core {

// Статусы ассистента для орба и HUD
enum class AssistantStatus {
    Idle,
    Wake,
    Listening,
    Thinking,
    Speaking,
    Error,
};

std::string status_to_string(AssistantStatus s);
std::string status_label_ru(AssistantStatus s);

struct EngineState {
    AssistantStatus status = AssistantStatus::Idle;
    float mic_level = 0.f;
    std::string last_stt_raw;
    std::string last_stt_normalized;
    std::string last_response;
    std::vector<std::string> event_log;
};

// Движок для GUI: фоновый голосовой цикл + текстовые команды
class GuiEngine {
public:
    using StateCallback = std::function<void()>;
    using MicTestCallback = std::function<void(const std::string&)>;

    GuiEngine();
    ~GuiEngine();

    void set_on_state_changed(StateCallback cb);

    bool is_running() const { return running_; }
    bool tts_muted() const { return tts_muted_; }
    void set_tts_muted(bool muted) { tts_muted_ = muted; }

    EngineState snapshot() const;

    void start();
    void stop();

    void submit_text(const std::string& text);

    // Запуск сценария (те же шаги, что и по голосу)
    std::string run_scenario(const std::string& scenario_id);

    // Тест микрофона в фоне (нужен запущенный движок)
    void request_mic_test(MicTestCallback on_complete);

    void append_log(const std::string& line);
    void clear_event_log();

    // Перезагрузка настроек и голосового моста после сохранения GUI
    void reload_runtime(bool reload_stt = true, bool reload_tts = true);

private:
    class Impl;
    Impl* impl_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> mic_test_pending_{false};
    bool tts_muted_ = false;
    mutable std::mutex state_mutex_;
    mutable std::mutex mic_test_mutex_;
    EngineState state_;
    StateCallback on_state_changed_;
    MicTestCallback mic_test_callback_;
    std::thread worker_;

    void voice_loop();
    void run_mic_test();
    std::string handle_text(const std::string& text);
    void set_status(AssistantStatus status);
    void set_mic_level(float level);
    void notify();
};

}  // namespace jarbis::core
