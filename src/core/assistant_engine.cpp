#include "jarbis/core/assistant_engine.hpp"

#include "jarbis/ai/llm_client.hpp"
#include "jarbis/ai/personality_profiles.hpp"
#include "jarbis/ai/shard_hard_responder.hpp"
#include "jarbis/ai/memory_module.hpp"
#include "jarbis/ai/response_parser.hpp"
#include "jarbis/ai/search_module.hpp"
#include "jarbis/commands/commands_module.hpp"
#include "jarbis/commands/confirmations.hpp"
#include "jarbis/commands/scenario_runner.hpp"
#include "jarbis/commands/window_manager.hpp"
#include "jarbis/config.hpp"
#include "jarbis/core/performance_profiles.hpp"
#include "jarbis/core/session_memory.hpp"
#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/voice/voice_bridge.hpp"

#include <iostream>

namespace jarbis::core {

class AssistantEngine::Impl {
public:
    ai::LlmClient llm;
    bool pending_lock_confirm = false;
};

AssistantEngine::AssistantEngine() : impl_(new Impl()) {}

AssistantEngine::~AssistantEngine() {
    delete impl_;
}

void AssistantEngine::clear_history() {
    impl_->llm.clear_history();
}

bool AssistantEngine::is_pending_lock_confirm() const {
    return impl_->pending_lock_confirm;
}

void AssistantEngine::clear_pending_lock_confirm() {
    impl_->pending_lock_confirm = false;
}

std::string AssistantEngine::process_text(const std::string& text) {
    const std::string raw_stt = strutil::trim(text);
    const auto stt = core::normalize_stt_text(raw_stt);
    if (stt.empty()) {
        return "Не расслышал, сэр.";
    }
    if (core::is_prompt_hallucination(stt)) {
        JLOG_INFO("STT hallucination filtered");
        return "Не расслышал, сэр.";
    }
    if (core::is_garbage_stt(stt)) {
        JLOG_INFO("STT garbage filtered");
        return "Не расслышал, сэр.";
    }

    const auto normalized = strutil::normalize_text(stt);
    JLOG_INFO("STT normalized: %s", normalized.c_str());

    if (impl_->pending_lock_confirm) {
        impl_->pending_lock_confirm = false;
        if (auto conf = commands::parse_confirmation(normalized)) {
            if (*conf) {
                return commands::lock_workstation();
            }
            return "Действие отменено, сэр.";
        }
    }

    if (auto local = commands::try_local_command(normalized)) {
        JLOG_INFO("path=local (ступень 1)");
        impl_->llm.clear_history();
        const std::string reply = [&]() -> std::string {
            if (ai::is_shard_hard()) {
                const std::string& result = *local;
                const auto lower = strutil::to_lower(result);
                const bool failed = strutil::contains_substr(lower, "не удалось") ||
                                    strutil::contains_substr(lower, "ошибк");
                return ai::shard_hard_respond(normalized, failed ? nullptr : &result, failed);
            }
            return *local;
        }();
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, reply);
        }
        return reply;
    }

    if (raw_stt != stt && core::is_launch_intent(normalized)) {
        const auto pre_llm = commands::open_app_from_stt_text(normalized);
        const auto pre_lower = strutil::to_lower(pre_llm);
        if (!pre_llm.empty() && !strutil::contains_substr(pre_lower, "не найдено")) {
            JLOG_INFO("path=local (phonetic retry)");
            impl_->llm.clear_history();
            return pre_llm;
        }
    }

    if (!uses_llm()) {
        if (core::is_launch_intent(normalized) || strutil::has_open_verb(normalized)) {
            const auto app_result = commands::open_app_from_stt_text(normalized);
            const auto app_lower = strutil::to_lower(app_result);
            if (!app_result.empty() && !strutil::contains_substr(app_lower, "не найдено")) {
                JLOG_INFO("path=local (fast open app)");
                if (ai::is_shard_hard()) {
                    return ai::shard_hard_respond(normalized, &app_result);
                }
                return app_result;
            }
        }
        if (ai::is_shard_hard()) {
            JLOG_INFO("path=shard_hard (local/ollama)");
            return ai::shard_hard_respond(normalized);
        }
        return core::fast_mode_fallback_message();
    }

    JLOG_INFO("path=LLM (ступень 2)");
    const bool launch_intent = core::is_launch_intent(normalized);

    const std::string ai_raw = impl_->llm.chat({{"user", normalized}});
    auto parsed = ai::parse_llm_response(ai_raw);

  if (!parsed.search_queries.empty() && launch_intent) {
        JLOG_WARN("LLM вернул SEARCH при intent открытия — поиск пропущен");
        parsed.search_queries.clear();
    }

    for (const auto& [key, value] : parsed.memories_to_save) {
        ai::save_memory_fact(key, value);
    }

    bool control_executed = false;
    std::string command_response;

    for (const auto& cmd : parsed.exec_commands) {
        std::string result;
        if (cmd == "start_work" || cmd.rfind("run_scenario:", 0) == 0) {
            const std::string scenario_id =
                cmd.rfind("run_scenario:", 0) == 0 ? cmd.substr(13) : "preset-start-work";
            result = commands::run_scenario(scenario_id);
            JLOG_INFO("LLM сценарий: %s", scenario_id.c_str());
        } else {
            result = commands::execute_command(cmd);
        }
        control_executed = true;
        if (result == commands::NEEDS_LOCK_CONFIRMATION) {
            impl_->pending_lock_confirm = true;
            return "Сэр, вы подтверждаете блокировку компьютера? Скажите «да» или «нет».";
        }
        command_response = result;
        if (!parsed.clean_text.empty()) {
            return parsed.clean_text;
        }
        return result;
    }

    if (!parsed.open_app_queries.empty()) {
        command_response = commands::open_app_by_query(parsed.open_app_queries.front(), normalized);
        control_executed = true;
        if (!parsed.clean_text.empty()) {
            const std::string reply = parsed.clean_text;
            if (!core::looks_like_session_question(normalized)) {
                core::record_session_exchange(normalized, reply);
            }
            return reply;
        }
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, command_response);
        }
        return command_response;
    }

    if (!parsed.close_app_queries.empty()) {
        command_response = commands::close_app_windows(parsed.close_app_queries.front());
        control_executed = true;
        if (!parsed.clean_text.empty()) {
            const std::string reply = parsed.clean_text;
            if (!core::looks_like_session_question(normalized)) {
                core::record_session_exchange(normalized, reply);
            }
            return reply;
        }
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, command_response);
        }
        return command_response;
    }

    if (!parsed.minimize_app_queries.empty()) {
        command_response = commands::minimize_app_windows(parsed.minimize_app_queries.front());
        control_executed = true;
        if (!parsed.clean_text.empty()) {
            const std::string reply = parsed.clean_text;
            if (!core::looks_like_session_question(normalized)) {
                core::record_session_exchange(normalized, reply);
            }
            return reply;
        }
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, command_response);
        }
        return command_response;
    }

    const bool need_stt_fallback = launch_intent && !control_executed &&
                                   (!parsed.search_queries.empty() || parsed.clean_text.empty());
    if (need_stt_fallback) {
        JLOG_INFO("Fallback OPEN_APP из STT");
        return commands::open_app_from_stt_text(normalized);
    }

    if (!parsed.search_queries.empty()) {
        const auto q = parsed.search_queries.front();
        const auto results = ai::search_web(q);
        JLOG_INFO("SEARCH: %s", q.c_str());
        const std::string summary = impl_->llm.chat(
            {{"user",
              "Результаты поиска:\n" + results + "\n\nКратко ответь на вопрос: " + normalized}});
        const auto clean = ai::parse_llm_response(summary);
        if (!clean.clean_text.empty()) {
            return clean.clean_text;
        }
        if (!summary.empty()) {
            return summary;
        }
        return "Ищу в интернете: " + q + ", сэр.";
    }

    if (!parsed.clean_text.empty()) {
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, parsed.clean_text);
        }
        return parsed.clean_text;
    }
    if (launch_intent) {
        const auto app_result = commands::open_app_from_stt_text(normalized);
        if (!core::looks_like_session_question(normalized)) {
            core::record_session_exchange(normalized, app_result);
        }
        return app_result;
    }
    if (!core::looks_like_session_question(normalized)) {
        core::record_session_exchange(normalized, ai_raw);
    }
    return ai_raw;
}

void AssistantEngine::run_text_loop() {
    std::cout << "JArbis C++ v" << config().version << " — текстовый режим. «exit» — выход.\n\n";
    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) {
            break;
        }
        if (line == "exit" || line == "выход") {
            break;
        }
        if (line.empty()) {
            continue;
        }
        const std::string reply = process_text(line);
        std::cout << "JArbis: " << reply << "\n\n";
        voice::speak(reply);
    }
}

void AssistantEngine::run_voice_loop() {
    if (!voice::is_voice_available()) {
        std::cout << "Голос недоступен — запустите scripts\\download_voice_deps.ps1\n";
        run_text_loop();
        return;
    }
    std::cout << "Голос: " << voice::active_backend_label() << "\n";
    std::cout << "JArbis C++ — голосовой режим.\n";
    while (true) {
        std::cout << "[«" << config().wake_word_name << "»…]\n";
        auto heard = voice::listen_once();
        if (!heard || heard->text.empty()) {
            continue;
        }
        std::cout << "Вы: " << heard->text << "\n";
        const std::string reply = process_text(heard->text);
        std::cout << "JArbis: " << reply << "\n\n";
        voice::speak(reply);
    }
}

}  // namespace jarbis::core
