#include "jarbis/core/gui_engine.hpp"

#include "jarbis/config.hpp"
#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/commands/scenario_runner.hpp"
#include "jarbis/core/assistant_engine.hpp"
#include "jarbis/core/event_bus.hpp"
#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/voice/voice_bridge.hpp"

#include <chrono>
#include <thread>

namespace jarbis::core {

std::string status_to_string(AssistantStatus s) {
    switch (s) {
        case AssistantStatus::Wake:
            return "wake";
        case AssistantStatus::Listening:
            return "listening";
        case AssistantStatus::Thinking:
            return "thinking";
        case AssistantStatus::Speaking:
            return "speaking";
        case AssistantStatus::Error:
            return "error";
        default:
            return "idle";
    }
}

std::string status_label_ru(AssistantStatus s) {
    switch (s) {
        case AssistantStatus::Wake:
            return "Активация";
        case AssistantStatus::Listening:
            return "Слушаю";
        case AssistantStatus::Thinking:
            return "Обработка";
        case AssistantStatus::Speaking:
            return "Ответ";
        case AssistantStatus::Error:
            return "Ошибка";
        default:
            return "Ожидание";
    }
}

class GuiEngine::Impl {
public:
    AssistantEngine engine;
};

GuiEngine::GuiEngine() : impl_(new Impl()) {}

GuiEngine::~GuiEngine() {
    stop();
    delete impl_;
}

void GuiEngine::set_on_state_changed(StateCallback cb) {
    on_state_changed_ = std::move(cb);
}

EngineState GuiEngine::snapshot() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return state_;
}

void GuiEngine::append_log(const std::string& line) {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.event_log.push_back(line);
        if (state_.event_log.size() > 100) {
            state_.event_log.erase(state_.event_log.begin());
        }
    }
    Event e;
    e.type = EventType::LogLine;
    e.text = line;
    EventBus::instance().publish(std::move(e));
    notify();
}

void GuiEngine::clear_event_log() {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.event_log.clear();
    }
    notify();
}

void GuiEngine::set_status(AssistantStatus status) {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.status = status;
    }
    Event e;
    e.type = EventType::StatusChanged;
    e.status = status;
    EventBus::instance().publish(std::move(e));
    notify();
}

void GuiEngine::set_mic_level(float level) {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.mic_level = level;
    }
    Event e;
    e.type = EventType::MicLevel;
    e.level = level;
    EventBus::instance().publish(std::move(e));
    notify();
}

void GuiEngine::notify() {
    if (on_state_changed_) {
        on_state_changed_();
    }
}

void GuiEngine::request_mic_test(MicTestCallback on_complete) {
    if (!running_) {
        if (on_complete) {
            on_complete("Сначала нажмите «Старт».");
        }
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mic_test_mutex_);
        mic_test_callback_ = std::move(on_complete);
    }
    mic_test_pending_ = true;
}

void GuiEngine::run_mic_test() {
    MicTestCallback cb;
    {
        std::lock_guard<std::mutex> lock(mic_test_mutex_);
        cb = std::move(mic_test_callback_);
        mic_test_callback_ = nullptr;
    }
    mic_test_pending_ = false;

    set_status(AssistantStatus::Listening);
    append_log("Тест микрофона…");

    const auto level_cb = [this](float lvl) { set_mic_level(lvl); };
    auto heard = voice::mic_test(level_cb);
    set_mic_level(0.f);

    std::string result;
    if (heard && heard->ok && !heard->text.empty()) {
        result = "Распознано: " + heard->text;
        append_log(result);
    } else {
        result = "Ничего не распознано. Проверьте микрофон.";
        append_log(result);
    }

    set_status(AssistantStatus::Idle);
    if (cb) {
        cb(result);
    }
}

void GuiEngine::reload_runtime(bool reload_stt, bool reload_tts) {
    try {
        jarbis::reload_config();
        if (reload_stt || reload_tts) {
            voice::reload_voice_runtime();
        }
        append_log("Настройки перезагружены (STT/TTS).");
    } catch (const std::exception& e) {
        JLOG_ERROR("reload_runtime: %s", e.what());
    }
}

std::string GuiEngine::run_scenario(const std::string& scenario_id) {
    set_status(AssistantStatus::Thinking);
    const std::string result = commands::run_scenario(scenario_id);
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.last_response = result;
    }
    Event resp;
    resp.type = EventType::Response;
    resp.text = result;
    EventBus::instance().publish(std::move(resp));
    append_log(result);
    set_status(AssistantStatus::Idle);
    return result;
}

std::string GuiEngine::handle_text(const std::string& text) {
    try {
        set_status(AssistantStatus::Thinking);
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            state_.last_stt_raw = text;
            state_.last_stt_normalized = normalize_stt_text(text);
        }
        notify();

        std::string final_reply = impl_->engine.process_text(text);
        const std::string lock_prompt = final_reply;
        bool spoke_lock_prompt = false;

        // Голосовое подтверждение блокировки ПК (без повторного wake word)
        if (impl_->engine.is_pending_lock_confirm()) {
            if (!tts_muted_) {
                set_status(AssistantStatus::Speaking);
                voice::speak(final_reply);
                spoke_lock_prompt = true;
            }
            set_status(AssistantStatus::Listening);
            append_log("Ожидание подтверждения блокировки…");
            const auto level_cb = [this](float lvl) { set_mic_level(lvl); };
            auto confirm = voice::listen_once(level_cb);
            set_mic_level(0.f);
            if (confirm && !confirm->text.empty()) {
                final_reply = impl_->engine.process_text(confirm->text);
            } else {
                impl_->engine.clear_pending_lock_confirm();
                final_reply = "Действие отменено, сэр.";
            }
        }

        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            state_.last_response = final_reply;
        }
        Event resp;
        resp.type = EventType::Response;
        resp.text = final_reply;
        EventBus::instance().publish(std::move(resp));
        append_log("Ответ: " + final_reply);
        set_status(AssistantStatus::Speaking);
        if (!tts_muted_ && (!spoke_lock_prompt || final_reply != lock_prompt)) {
            voice::speak(final_reply);
        }
        set_status(AssistantStatus::Idle);
        return final_reply;
    } catch (const std::exception& e) {
        JLOG_ERROR("handle_text: %s", e.what());
        set_status(AssistantStatus::Error);
        return "Ошибка обработки, сэр.";
    }
}

void GuiEngine::submit_text(const std::string& text) {
    if (text.empty()) {
        return;
    }
    std::thread([this, text]() { handle_text(text); }).detach();
}

void GuiEngine::start() {
    if (running_) {
        return;
    }
    if (!voice::is_voice_available()) {
        append_log("Голос недоступен — запустите scripts\\download_voice_deps.ps1");
        return;
    }
    if (config().app_scan_on_startup) {
        try {
            append_log("Проверка индекса приложений…");
            const auto entries = commands::load_or_build_index();
            append_log("Индекс приложений: " + std::to_string(entries.size()) + " записей");
        } catch (...) {
            append_log("Не удалось обновить индекс приложений.");
        }
    }
    stop_requested_ = false;
    running_ = true;
    append_log("Движок запущен.");
    EventBus::instance().publish({EventType::EngineStarted, AssistantStatus::Idle, 0.f, {}});
    worker_ = std::thread([this]() { voice_loop(); });
}

void GuiEngine::stop() {
    if (!running_) {
        return;
    }
    stop_requested_ = true;
    mic_test_pending_ = false;
    voice::stop_speech();
    running_ = false;
    if (worker_.joinable()) {
        worker_.join();
    }
    set_mic_level(0.f);
    set_status(AssistantStatus::Idle);
    append_log("Движок остановлен.");
    EventBus::instance().publish({EventType::EngineStopped, AssistantStatus::Idle, 0.f, {}});
}

void GuiEngine::voice_loop() {
    while (!stop_requested_) {
        if (mic_test_pending_) {
            run_mic_test();
            continue;
        }

        set_status(AssistantStatus::Idle);
        append_log("Ожидание «" + config().wake_word_name + "»…");

        const auto level_cb = [this](float lvl) { set_mic_level(lvl); };
        auto heard = voice::listen_once(level_cb);
        set_mic_level(0.f);

        if (stop_requested_) {
            break;
        }
        if (!heard || heard->text.empty()) {
            set_status(AssistantStatus::Idle);
            continue;
        }
        if (is_unreliable_stt(heard->text, heard->logprob)) {
            append_log("STT отклонён: низкая уверенность или шум");
            if (!tts_muted_) {
                voice::speak("Не расслышал, сэр.");
            }
            set_status(AssistantStatus::Idle);
            continue;
        }
        append_log("STT: " + heard->text);
        handle_text(heard->text);
    }
}

}  // namespace jarbis::core
