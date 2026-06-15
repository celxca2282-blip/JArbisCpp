#include "jarbis/voice/native/native_voice.hpp"

#include "jarbis/config.hpp"
#include "jarbis/core/stt_text_utils.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/voice/native/audio_capture.hpp"
#include "jarbis/voice/native/piper_tts.hpp"
#include "jarbis/voice/native/sapi_tts.hpp"
#include "jarbis/voice/native/vosk_wake.hpp"
#include "jarbis/voice/native/whisper_stt.hpp"

#include <chrono>
#include <thread>

namespace jarbis::voice::native {

namespace {

bool g_inited = false;

std::string strip_wake_prefix(const std::string& text) {
    auto s = strutil::trim(text);
    const auto low = strutil::to_lower(strutil::replace_yo(s));
    static const char* prefixes[] = {"джарвис", "jarvis", "jarwis"};
    for (const auto* p : prefixes) {
        const std::string pref = p;
        if (low.rfind(pref, 0) == 0) {
            size_t cut = pref.size();
            while (cut < s.size() && (s[cut] == ' ' || s[cut] == ',')) {
                ++cut;
            }
            return strutil::trim(s.substr(cut));
        }
    }
    return s;
}

// Запись и распознавание одной команды после wake word
std::optional<VoiceResult> transcribe_command(LevelCallback on_level, float max_sec) {
    std::vector<float> pcm;
    const auto& c = config();
    const float max_dur = max_sec > 0.f ? max_sec : static_cast<float>(c.stt_max_record_duration_sec);
    if (!record_until_silence(pcm, max_dur, 0.f, on_level, c.stt_input_device)) {
        return std::nullopt;
    }
    std::optional<float> logprob;
    auto text = whisper_transcribe(pcm, &logprob);
    text = strip_wake_prefix(text);
    if (text.empty()) {
        return std::nullopt;
    }
    VoiceResult r;
    r.text = text;
    r.logprob = logprob;
    r.ok = true;
    return r;
}

}  // namespace

std::string backend_label() {
    return "native (whisper + Piper/SAPI + Vosk)";
}

bool is_available() {
    const bool tts_ok = piper_available() || sapi_available();
    return tts_ok && std::filesystem::exists(resolve_whisper_model_path());
}

bool init() {
    if (g_inited) {
        return true;
    }
    if (!is_available()) {
        return false;
    }
    if (!whisper_init(resolve_whisper_model_path())) {
        return false;
    }
    vosk_wake_init();
    piper_warmup(config().piper_voice);
    g_inited = true;
    JLOG_INFO("Нативный голосовой стек инициализирован");
    return true;
}

void shutdown() {
    whisper_shutdown();
    vosk_wake_shutdown();
    g_inited = false;
}

std::optional<VoiceResult> listen_once(LevelCallback on_level) {
    if (!init()) {
        return std::nullopt;
    }
    try {
        if (!wait_for_wake_word(on_level, config().stt_input_device)) {
            return std::nullopt;
        }

        play_activation_sound();
        const auto delay_ms =
            static_cast<int>(config().stt_post_activation_delay_sec * 1000.0);
        if (delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
        }

        auto heard = transcribe_command(on_level, 0.f);
        const auto& c = config();

        if ((!heard || !heard->ok) && c.stt_retry_on_low_confidence) {
            JLOG_INFO("Повторная запись STT (тишина или пустой результат)...");
            heard = transcribe_command(on_level, 4.f);
        }

        if (heard && heard->logprob.has_value() && !core::is_confidence_acceptable(*heard->logprob) &&
            c.stt_retry_on_low_confidence) {
            JLOG_INFO("Повторная запись STT (низкая уверенность)...");
            auto retry = transcribe_command(on_level, 3.f);
            if (retry && retry->logprob.has_value() && core::is_confidence_acceptable(*retry->logprob)) {
                return retry;
            }
            if (retry && retry->logprob.has_value() && heard->logprob.has_value() &&
                *retry->logprob > *heard->logprob) {
                heard = retry;
            }
        }

        if (heard && heard->logprob.has_value() && !core::is_confidence_acceptable(*heard->logprob)) {
            return std::nullopt;
        }

        return heard;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<VoiceResult> mic_test(LevelCallback on_level) {
    if (!init()) {
        return std::nullopt;
    }
    std::vector<float> pcm;
    if (!record_pcm(4.f, pcm, on_level, config().stt_input_device)) {
        VoiceResult r;
        r.ok = false;
        return r;
    }
    std::optional<float> logprob;
    auto text = whisper_transcribe(pcm, &logprob);
    VoiceResult r;
    r.text = text;
    r.logprob = logprob;
    r.ok = !text.empty();
    return r;
}

bool speak(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    const auto& eng = config().tts_engine;
    if (eng == "sapi") {
        return sapi_speak(text);
    }
    if (eng == "piper" || eng.empty()) {
        if (piper_speak(text, config().piper_voice)) {
            return true;
        }
        if (sapi_available()) {
            JLOG_WARN("Piper недоступен — fallback на Windows SAPI");
            return sapi_speak(text);
        }
        return false;
    }
    return piper_speak(text, config().piper_voice);
}

std::vector<MicDevice> list_input_devices() {
    return list_capture_devices();
}

std::vector<VoicePreset> list_voice_presets() {
    std::vector<VoicePreset> list;
    static const struct {
        const char* id;
        const char* label;
    } kVoices[] = {
        {"jarvis_hd", "◆ Джарвис HD — Руслан"},
        {"jarvis_dmitri", "◆ Дмитрий — мужской"},
        {"jarvis_denis", "◆ Денис — спокойный"},
        {"irina_female", "◆ Ирина — женский"},
    };
    static const char* piper_ids[] = {"ru_RU-ruslan-medium", "ru_RU-dmitri-medium", "ru_RU-denis-medium",
                                      "ru_RU-irina-medium"};
    for (size_t i = 0; i < 4; ++i) {
        VoicePreset p;
        p.id = kVoices[i].id;
        p.label = kVoices[i].label;
        p.engine = "piper";
        p.piper_voice = piper_ids[i];
        p.tts_voice = "ru-RU-DmitryNeural";
        p.tts_rate = "+0%";
        p.tts_pitch = "+0Hz";
        p.offline = true;
        p.downloaded = piper_model_on_disk(piper_ids[i]);
        list.push_back(std::move(p));
    }
    VoicePreset sapi_p;
    sapi_p.id = "windows_sapi_ru";
    sapi_p.label = "○ Windows SAPI — русский (встроенный)";
    sapi_p.engine = "sapi";
    sapi_p.tts_voice = "ru-RU";
    sapi_p.tts_rate = "+0%";
    sapi_p.tts_pitch = "+0Hz";
    sapi_p.offline = true;
    sapi_p.downloaded = sapi_available();
    list.push_back(std::move(sapi_p));
    return list;
}

bool preview_voice_preset(const std::string& preset_id) {
    for (const auto& p : list_voice_presets()) {
        if (p.id == preset_id) {
            if (p.engine == "sapi") {
                return sapi_speak("Сэр, системы в норме. Так будет звучать мой голос.");
            }
            return piper_speak("Сэр, системы в норме. Так будет звучать мой голос.", p.piper_voice);
        }
    }
    return false;
}

bool download_piper_voice(const std::string& piper_voice_id) {
    return piper_download_model(piper_voice_id);
}

bool reload_runtime() {
    whisper_reload();
    return true;
}

}  // namespace jarbis::voice::native
