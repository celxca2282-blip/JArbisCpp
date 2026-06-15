#include "jarbis/voice/native/sapi_tts.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/voice/native/speech_shared.hpp"

#include <windows.h>
#include <sapi.h>
#include <sphelper.h>

#include <algorithm>
#include <cstdlib>
#include <string>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace jarbis::voice::native {

namespace {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

// Преобразует TTS_RATE (+0%, -50%) в шкалу SAPI -10..10
int parse_sapi_rate(const std::string& rate) {
    if (rate.empty()) {
        return 0;
    }
    std::string digits;
    for (char ch : rate) {
        if (ch == '-' || ch == '+' || (ch >= '0' && ch <= '9')) {
            digits += ch;
        }
    }
    if (digits.empty()) {
        return 0;
    }
    const int pct = std::atoi(digits.c_str());
    const int scaled = pct / 10;
    if (scaled > 10) {
        return 10;
    }
    if (scaled < -10) {
        return -10;
    }
    return scaled;
}

ISpVoice* get_sapi_voice() {
    static ISpVoice* voice = nullptr;
    static bool com_ready = false;
    if (!com_ready) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        com_ready = true;
    }
    if (!voice) {
        const HRESULT hr =
            CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&voice));
        if (FAILED(hr) || !voice) {
            return nullptr;
        }
    }
    return voice;
}

// Выбирает русский голос SAPI или по имени из конфига
bool apply_sapi_voice(ISpVoice* voice) {
    if (!voice) {
        return false;
    }
    try {
        const auto& c = config();
        const std::string want = c.tts_sapi_voice.empty() ? c.tts_voice : c.tts_sapi_voice;
        if (!want.empty()) {
            const std::wstring wwant = utf8_to_wide(want);
            ISpObjectToken* token = nullptr;
            if (SUCCEEDED(SpFindBestToken(SPCAT_VOICES, wwant.c_str(), nullptr, &token)) && token) {
                voice->SetVoice(token);
                token->Release();
                return true;
            }
        }
        ISpObjectToken* ru = nullptr;
        if (SUCCEEDED(SpFindBestToken(SPCAT_VOICES, L"Language=419", nullptr, &ru)) && ru) {
            voice->SetVoice(ru);
            ru->Release();
            return true;
        }
    } catch (...) {
    }
    return false;
}

// Ждёт окончания SAPI или отмены
bool wait_sapi_done(ISpVoice* voice, DWORD timeout_ms) {
    const DWORD step = 40;
    DWORD waited = 0;
    while (waited < timeout_ms) {
        if (speech_cancel_flag().load()) {
            voice->Speak(nullptr, SPF_PURGEBEFORESPEAK | SPF_ASYNC, nullptr);
            return false;
        }
        SPVOICESTATUS status{};
        if (FAILED(voice->GetStatus(&status, nullptr))) {
            return false;
        }
        if (status.dwRunningState == SPRS_DONE) {
            return true;
        }
        Sleep(step);
        waited += step;
    }
    voice->Speak(nullptr, SPF_PURGEBEFORESPEAK | SPF_ASYNC, nullptr);
    return false;
}

}  // namespace

bool sapi_available() {
    return get_sapi_voice() != nullptr;
}

bool sapi_speak(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    auto* voice = get_sapi_voice();
    if (!voice) {
        return false;
    }
    try {
        speech_clear_cancel();
        apply_sapi_voice(voice);
        voice->SetRate(parse_sapi_rate(config().tts_rate));

        const std::wstring wide = utf8_to_wide(text);
        if (wide.empty()) {
            return false;
        }
        const HRESULT hr = voice->Speak(wide.c_str(), SPF_ASYNC, nullptr);
        if (FAILED(hr)) {
            JLOG_ERROR("sapi_speak: Speak failed hr=0x%lx", static_cast<unsigned long>(hr));
            return false;
        }
        const DWORD budget = static_cast<DWORD>(std::min<size_t>(text.size() * 80 + 3000, 120000));
        return wait_sapi_done(voice, budget);
    } catch (const std::exception& e) {
        JLOG_ERROR("sapi_speak: %s", e.what());
        return false;
    }
}

void sapi_stop() {
    speech_request_cancel();
    if (auto* voice = get_sapi_voice()) {
        voice->Speak(nullptr, SPF_PURGEBEFORESPEAK | SPF_ASYNC, nullptr);
    }
}

}  // namespace jarbis::voice::native
