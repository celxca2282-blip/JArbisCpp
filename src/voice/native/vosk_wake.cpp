#include "jarbis/voice/native/vosk_wake.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/voice/native/audio_capture.hpp"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <vector>

namespace jarbis::voice::native {

namespace {

std::atomic<bool> g_stop{false};

using vosk_model_new_fn = void* (*)(const char*);
using vosk_model_free_fn = void (*)(void*);
using vosk_recognizer_new_fn = void* (*)(void*, float);
using vosk_recognizer_free_fn = void (*)(void*);
using vosk_recognizer_accept_waveform_fn = int (*)(void*, const char*, int);
using vosk_recognizer_partial_result_fn = const char* (*)(void*);
using vosk_recognizer_result_fn = const char* (*)(void*);
using vosk_recognizer_reset_fn = void (*)(void*);
using vosk_set_log_level_fn = void (*)(int);

struct VoskApi {
    HMODULE dll = nullptr;
    vosk_model_new_fn model_new = nullptr;
    vosk_model_free_fn model_free = nullptr;
    vosk_recognizer_new_fn recognizer_new = nullptr;
    vosk_recognizer_free_fn recognizer_free = nullptr;
    vosk_recognizer_accept_waveform_fn accept = nullptr;
    vosk_recognizer_partial_result_fn partial = nullptr;
    vosk_recognizer_result_fn result = nullptr;
    vosk_recognizer_reset_fn reset = nullptr;
    vosk_set_log_level_fn set_log = nullptr;
    void* model = nullptr;
};

std::mutex g_mutex;
VoskApi g_vosk;

std::filesystem::path vosk_dll_path() {
    const auto p = config().base_dir / "third_party" / "vosk" / "libvosk.dll";
    if (std::filesystem::exists(p)) {
        return p;
    }
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path() / "third_party" / "vosk" / "libvosk.dll";
}

std::filesystem::path vosk_model_path() {
    const auto p = config().data_dir / "models" / "vosk" / "vosk-model-small-ru-0.22";
    if (std::filesystem::exists(p)) {
        return p;
    }
    return config().base_dir / "third_party" / "models" / "vosk" / "vosk-model-small-ru-0.22";
}

bool text_has_wake_word(const std::string& text) {
    const auto low = strutil::to_lower(strutil::replace_yo(text));
    const auto wake = strutil::to_lower(strutil::replace_yo(config().wake_word_name));
    if (!wake.empty() && low.find(wake) != std::string::npos) {
        return true;
    }
    static const char* aliases[] = {"джарвис", "jarvis", "jarwis", "jarves", "charvis"};
    for (const auto* a : aliases) {
        if (low.find(a) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool vosk_wake_available() {
    return std::filesystem::exists(vosk_dll_path()) && std::filesystem::exists(vosk_model_path());
}

bool vosk_wake_init() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_vosk.model) {
        return true;
    }
    if (!vosk_wake_available()) {
        return false;
    }
    g_vosk.dll = LoadLibraryW(vosk_dll_path().wstring().c_str());
    if (!g_vosk.dll) {
        return false;
    }
    g_vosk.model_new = reinterpret_cast<vosk_model_new_fn>(GetProcAddress(g_vosk.dll, "vosk_model_new"));
    g_vosk.model_free = reinterpret_cast<vosk_model_free_fn>(GetProcAddress(g_vosk.dll, "vosk_model_free"));
    g_vosk.recognizer_new =
        reinterpret_cast<vosk_recognizer_new_fn>(GetProcAddress(g_vosk.dll, "vosk_recognizer_new"));
    g_vosk.recognizer_free =
        reinterpret_cast<vosk_recognizer_free_fn>(GetProcAddress(g_vosk.dll, "vosk_recognizer_free"));
    g_vosk.accept = reinterpret_cast<vosk_recognizer_accept_waveform_fn>(
        GetProcAddress(g_vosk.dll, "vosk_recognizer_accept_waveform"));
    g_vosk.partial =
        reinterpret_cast<vosk_recognizer_partial_result_fn>(GetProcAddress(g_vosk.dll, "vosk_recognizer_partial_result"));
    g_vosk.result = reinterpret_cast<vosk_recognizer_result_fn>(GetProcAddress(g_vosk.dll, "vosk_recognizer_result"));
    g_vosk.reset = reinterpret_cast<vosk_recognizer_reset_fn>(GetProcAddress(g_vosk.dll, "vosk_recognizer_reset"));
    g_vosk.set_log = reinterpret_cast<vosk_set_log_level_fn>(GetProcAddress(g_vosk.dll, "vosk_set_log_level"));
    if (!g_vosk.model_new || !g_vosk.recognizer_new) {
        return false;
    }
    if (g_vosk.set_log) {
        g_vosk.set_log(-1);
    }
    g_vosk.model = g_vosk.model_new(vosk_model_path().string().c_str());
    return g_vosk.model != nullptr;
}

void vosk_wake_shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_vosk.model && g_vosk.model_free) {
        g_vosk.model_free(g_vosk.model);
    }
    g_vosk.model = nullptr;
    if (g_vosk.dll) {
        FreeLibrary(g_vosk.dll);
    }
    g_vosk = {};
}

void request_wake_stop() {
    g_stop = true;
}

void clear_wake_stop() {
    g_stop = false;
}

bool wait_for_wake_word(LevelCallback on_level, const std::string& device_id) {
    if (!vosk_wake_init()) {
        JLOG_WARN("Vosk недоступен — fallback: короткая запись перед STT");
        std::vector<float> pcm;
        return record_pcm(2.f, pcm, on_level, device_id);
    }

    void* rec = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        rec = g_vosk.recognizer_new(g_vosk.model, 16000.f);
    }
    if (!rec) {
        return false;
    }
    clear_wake_stop();
    clear_capture_abort();

    while (!g_stop.load()) {
        std::vector<float> chunk;
        if (!record_pcm(0.4f, chunk, on_level, device_id) || chunk.empty()) {
            continue;
        }
        std::vector<int16_t> pcm16(chunk.size());
        for (size_t i = 0; i < chunk.size(); ++i) {
            pcm16[i] = static_cast<int16_t>(std::max(-1.f, std::min(1.f, chunk[i])) * 32767.f);
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        g_vosk.accept(rec, reinterpret_cast<const char*>(pcm16.data()),
                      static_cast<int>(pcm16.size() * sizeof(int16_t)));
        const char* partial = g_vosk.partial(rec);
        if (partial && text_has_wake_word(partial)) {
            if (g_vosk.recognizer_free) {
                g_vosk.recognizer_free(rec);
            }
            if (on_level) {
                on_level(0.f);
            }
            return true;
        }
    }
    if (g_vosk.recognizer_free) {
        g_vosk.recognizer_free(rec);
    }
    return false;
}

}  // namespace jarbis::voice::native
