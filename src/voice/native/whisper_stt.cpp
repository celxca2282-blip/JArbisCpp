#include "jarbis/voice/native/whisper_stt.hpp"

#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <whisper.h>

#include <mutex>
#include <sstream>
#include <thread>

namespace jarbis::voice::native {

namespace {

std::mutex g_mutex;
whisper_context* g_ctx = nullptr;
std::filesystem::path g_model_path;
thread_local std::string g_prompt_buf;

std::string model_name_to_ggml(const std::string& name) {
    const auto n = strutil::to_lower(name);
    if (n == "tiny") {
        return "ggml-tiny.bin";
    }
    if (n == "base") {
        return "ggml-base.bin";
    }
    if (n == "small") {
        return "ggml-small.bin";
    }
    if (n == "medium") {
        return "ggml-medium.bin";
    }
    if (n.find("large") != std::string::npos) {
        return "ggml-large-v3.bin";
    }
    return "ggml-small.bin";
}

}  // namespace

std::filesystem::path resolve_whisper_model_path() {
    const auto& c = config();
    const auto fname = model_name_to_ggml(c.stt_model_name);
    const auto local = c.data_dir / "models" / "whisper" / fname;
    if (std::filesystem::exists(local)) {
        return local;
    }
    const auto third = c.base_dir / "third_party" / "models" / "whisper" / fname;
    if (std::filesystem::exists(third)) {
        return third;
    }
    return local;
}

std::string whisper_compute_label() {
    if (config().stt_force_cpu) {
        return "CPU (forced)";
    }
#if defined(GGML_USE_CUDA)
    return "CUDA GPU";
#else
    return "CPU";
#endif
}

bool whisper_init(const std::filesystem::path& model_path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ctx && g_model_path == model_path) {
        return true;
    }
    whisper_free(g_ctx);
    g_ctx = nullptr;
    if (!std::filesystem::exists(model_path)) {
        JLOG_WARN("Whisper модель не найдена: %s", model_path.string().c_str());
        return false;
    }
    whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = !config().stt_force_cpu;
    g_ctx = whisper_init_from_file_with_params(model_path.string().c_str(), cparams);
    if (!g_ctx) {
        JLOG_ERROR("whisper_init_from_file failed");
        return false;
    }
    g_model_path = model_path;
    JLOG_INFO("Whisper загружен: %s", model_path.filename().string().c_str());
    return true;
}

void whisper_shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    whisper_free(g_ctx);
    g_ctx = nullptr;
    g_model_path.clear();
}

bool whisper_ready() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_ctx != nullptr;
}

bool whisper_reload() {
    whisper_shutdown();
    return whisper_init(resolve_whisper_model_path());
}

std::string build_whisper_initial_prompt() {
    try {
        const auto& c = config();
        std::ostringstream os;
        os << "Голосовые команды Windows на русском. Кодовое слово: " << c.wake_word_name << ". ";
        os << "Голосовые команды: открой, запусти, крой, пусти, грой. ";
        const auto names = commands::get_top_app_names_for_prompt(c.stt_prompt_app_limit);
        if (!names.empty()) {
            os << "Программы: ";
            for (size_t i = 0; i < names.size(); ++i) {
                if (i > 0) {
                    os << ", ";
                }
                os << names[i];
            }
            os << ".";
        }
        return os.str();
    } catch (const std::exception& e) {
        JLOG_WARN("build_whisper_initial_prompt: %s", e.what());
        return {};
    }
}

std::string whisper_transcribe(const std::vector<float>& pcm, std::optional<float>* avg_logprob) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ctx || pcm.empty()) {
        return {};
    }
    try {
        const auto& c = config();
        const int beam = std::max(1, c.stt_beam_size);

        whisper_full_params wparams = whisper_full_default_params(
            beam > 1 ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
        wparams.language = "ru";
        wparams.translate = false;
        wparams.print_progress = false;
        wparams.print_realtime = false;
        wparams.print_timestamps = false;
        wparams.no_context = true;
        wparams.single_segment = true;
        wparams.n_threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        if (beam > 1) {
            wparams.beam_search.beam_size = beam;
        }

        wparams.no_speech_thold = 0.6f;
        wparams.logprob_thold = -1.0f;
        wparams.entropy_thold = 2.4f;

        g_prompt_buf = build_whisper_initial_prompt();
        if (!g_prompt_buf.empty()) {
            wparams.initial_prompt = g_prompt_buf.c_str();
        }

        if (whisper_full(g_ctx, wparams, pcm.data(), static_cast<int>(pcm.size())) != 0) {
            return {};
        }

        std::string text;
        double plog_sum = 0.0;
        int plog_n = 0;
        const int n = whisper_full_n_segments(g_ctx);
        for (int i = 0; i < n; ++i) {
            text += whisper_full_get_segment_text(g_ctx, i);
            const int nt = whisper_full_n_tokens(g_ctx, i);
            for (int t = 0; t < nt; ++t) {
                const auto td = whisper_full_get_token_data(g_ctx, i, t);
                if (td.id >= whisper_token_eot(g_ctx)) {
                    continue;
                }
                plog_sum += td.plog;
                ++plog_n;
            }
        }
        if (avg_logprob && plog_n > 0) {
            *avg_logprob = static_cast<float>(plog_sum / plog_n);
        }
        return strutil::trim(text);
    } catch (const std::exception& e) {
        JLOG_ERROR("whisper_transcribe: %s", e.what());
        return {};
    }
}

}  // namespace jarbis::voice::native
