#include "jarbis/voice/native/piper_tts.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/voice/native/audio_capture.hpp"
#include "jarbis/voice/native/speech_shared.hpp"

#include <cstring>

#include <nlohmann/json.hpp>

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace jarbis::voice::native {

namespace {

struct VoiceFile {
    const char* id;
    const char* hf;
    const char* fname;
};

struct PcmCacheEntry {
    std::vector<int16_t> samples;
    int sample_rate = 22050;
};

std::atomic<bool> g_speak_active{false};
std::mutex g_cache_mtx;
std::unordered_map<std::string, PcmCacheEntry> g_pcm_cache;

std::string cache_key(const std::string& text, const std::string& voice_id) {
    return voice_id + "|" + text;
}

// Подготавливает текст для Piper (как в Python)
std::string prepare_piper_text(const std::string& text) {
    std::string s = text;
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    if (!s.empty() && s.back() != '.' && s.back() != '!' && s.back() != '?') {
        s += '.';
    }
    return s;
}

const VoiceFile* voice_meta(const std::string& voice_id) {
    static const VoiceFile kVoices[] = {
        {"ru_RU-ruslan-medium", "ru/ru_RU/ruslan/medium", "ru_RU-ruslan-medium"},
        {"ru_RU-dmitri-medium", "ru/ru_RU/dmitri/medium", "ru_RU-dmitri-medium"},
        {"ru_RU-denis-medium", "ru/ru_RU/denis/medium", "ru_RU-denis-medium"},
        {"ru_RU-irina-medium", "ru/ru_RU/irina/medium", "ru_RU-irina-medium"},
    };
    for (const auto& v : kVoices) {
        if (voice_id == v.id) {
            return &v;
        }
    }
    return nullptr;
}

std::filesystem::path voice_folder(const std::string& voice_id) {
    return config().data_dir / "voices" / "piper" / voice_id;
}

int read_piper_sample_rate(const std::filesystem::path& json_path) {
    try {
        std::ifstream in(json_path);
        nlohmann::json j;
        in >> j;
        if (j.contains("audio") && j["audio"].contains("sample_rate")) {
            return j["audio"]["sample_rate"].get<int>();
        }
    } catch (...) {
    }
    return 22050;
}

// Синтез через piper.exe --output_raw (без WAV на диске)
bool synthesize_piper_pcm(const std::string& prepared, const std::string& voice_id, PcmCacheEntry& out) {
    const auto* meta = voice_meta(voice_id);
    if (!meta || !piper_available()) {
        return false;
    }
    const auto folder = voice_folder(voice_id);
    const auto onnx = folder / (std::string(meta->fname) + ".onnx");
    const auto json = folder / (std::string(meta->fname) + ".onnx.json");
    if (!std::filesystem::exists(onnx) || !std::filesystem::exists(json)) {
        return false;
    }
    out.sample_rate = read_piper_sample_rate(json);

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;
    HANDLE stdin_read = nullptr;
    HANDLE stdin_write = nullptr;
    if (!CreatePipe(&stdout_read, &stdout_write, &sa, 0) ||
        !CreatePipe(&stdin_read, &stdin_write, &sa, 0)) {
        return false;
    }
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0);

    std::ostringstream cmd;
    cmd << "\"" << piper_exe_path().string() << "\"";
    cmd << " --model \"" << onnx.string() << "\"";
    cmd << " --config \"" << json.string() << "\"";
    cmd << " --output_raw";

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = stdout_write;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = stdin_read;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi{};
    std::string cmd_str = cmd.str();
    std::vector<char> cmd_buf(cmd_str.begin(), cmd_str.end());
    cmd_buf.push_back('\0');

    const auto cwd = piper_exe_path().parent_path();
    if (!CreateProcessA(nullptr, cmd_buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                        cwd.string().c_str(), &si, &pi)) {
        CloseHandle(stdout_read);
        CloseHandle(stdout_write);
        CloseHandle(stdin_read);
        CloseHandle(stdin_write);
        return false;
    }

    CloseHandle(stdout_write);
    CloseHandle(stdin_read);

    DWORD written = 0;
    WriteFile(stdin_write, prepared.data(), static_cast<DWORD>(prepared.size()), &written, nullptr);
    CloseHandle(stdin_write);

    std::vector<uint8_t> raw;
    raw.reserve(65536);
    uint8_t chunk[8192];
    while (true) {
        if (speech_cancel_flag().load()) {
            TerminateProcess(pi.hProcess, 1);
            break;
        }
        DWORD avail = 0;
        if (PeekNamedPipe(stdout_read, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            DWORD read_bytes = 0;
            const DWORD to_read = avail > sizeof(chunk) ? static_cast<DWORD>(sizeof(chunk)) : avail;
            if (ReadFile(stdout_read, chunk, to_read, &read_bytes, nullptr) && read_bytes > 0) {
                raw.insert(raw.end(), chunk, chunk + read_bytes);
            }
        }
        const DWORD wait = WaitForSingleObject(pi.hProcess, 10);
        if (wait == WAIT_OBJECT_0) {
            while (PeekNamedPipe(stdout_read, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
                DWORD read_bytes = 0;
                const DWORD to_read = avail > sizeof(chunk) ? static_cast<DWORD>(sizeof(chunk)) : avail;
                if (ReadFile(stdout_read, chunk, to_read, &read_bytes, nullptr) && read_bytes > 0) {
                    raw.insert(raw.end(), chunk, chunk + read_bytes);
                }
            }
            break;
        }
    }

    CloseHandle(stdout_read);
    WaitForSingleObject(pi.hProcess, 5000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (raw.size() < 4 || speech_cancel_flag().load()) {
        return false;
    }
    if (raw.size() % 2 != 0) {
        raw.resize(raw.size() - 1);
    }
    out.samples.resize(raw.size() / 2);
    std::memcpy(out.samples.data(), raw.data(), raw.size());
    return !out.samples.empty();
}

}  // namespace

std::filesystem::path piper_exe_path() {
    const auto local_piper = config().base_dir / "third_party" / "piper" / "piper.exe";
    if (std::filesystem::exists(local_piper)) {
        return local_piper;
    }
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const auto exe_piper = std::filesystem::path(buf).parent_path() / "third_party" / "piper" / "piper.exe";
    if (std::filesystem::exists(exe_piper)) {
        return exe_piper;
    }
    return local_piper;
}

bool piper_available() {
    return std::filesystem::exists(piper_exe_path());
}

bool piper_model_on_disk(const std::string& voice_id) {
    const auto vid = voice_id.empty() ? config().piper_voice : voice_id;
    const auto* meta = voice_meta(vid);
    if (!meta) {
        return false;
    }
    const auto folder = voice_folder(vid);
    const auto onnx = folder / (std::string(meta->fname) + ".onnx");
    const auto json = folder / (std::string(meta->fname) + ".onnx.json");
    return std::filesystem::exists(onnx) && std::filesystem::exists(json) &&
           std::filesystem::file_size(onnx) > 1'000'000;
}

bool piper_download_model(const std::string& voice_id) {
    const auto vid = voice_id.empty() ? config().piper_voice : voice_id;
    const auto* meta = voice_meta(vid);
    if (!meta) {
        return false;
    }
    try {
        const auto folder = voice_folder(vid);
        std::filesystem::create_directories(folder);
        const std::string base = "https://huggingface.co/rhasspy/piper-voices/resolve/main/" +
                                 std::string(meta->hf) + "/" + meta->fname;
        const auto onnx = folder / (std::string(meta->fname) + ".onnx");
        const auto json = folder / (std::string(meta->fname) + ".onnx.json");
        std::ostringstream ps;
        ps << "powershell -NoProfile -ExecutionPolicy Bypass -Command \"";
        ps << "$ProgressPreference='SilentlyContinue'; ";
        ps << "Invoke-WebRequest -Uri '" << base << ".onnx' -OutFile '" << onnx.string() << "'; ";
        ps << "Invoke-WebRequest -Uri '" << base << ".onnx.json' -OutFile '" << json.string() << "'\"";
        const int code = std::system(ps.str().c_str());
        return code == 0 && piper_model_on_disk(vid);
    } catch (...) {
        return false;
    }
}

bool piper_warmup(const std::string& voice_id) {
    try {
        const auto vid = voice_id.empty() ? config().piper_voice : voice_id;
        if (!piper_model_on_disk(vid)) {
            return false;
        }
        PcmCacheEntry pcm;
        if (!synthesize_piper_pcm(".", vid, pcm)) {
            return false;
        }
        JLOG_INFO("Piper прогрет (output_raw)");
        return true;
    } catch (...) {
        return false;
    }
}

bool piper_speak(const std::string& text, const std::string& voice_id) {
    if (text.empty() || !piper_available()) {
        return false;
    }
    const auto prepared = prepare_piper_text(text);
    const auto vid = voice_id.empty() ? config().piper_voice : voice_id;
    if (!piper_model_on_disk(vid)) {
        JLOG_WARN("Piper модель не скачана: %s", vid.c_str());
        return false;
    }
    try {
        speech_clear_cancel();
        g_speak_active = true;

        const auto key = cache_key(prepared, vid);
        PcmCacheEntry pcm;
        bool from_cache = false;
        {
            std::lock_guard<std::mutex> lock(g_cache_mtx);
            const auto it = g_pcm_cache.find(key);
            if (it != g_pcm_cache.end() && !it->second.samples.empty()) {
                pcm = it->second;
                from_cache = true;
            }
        }
        if (!from_cache) {
            if (!synthesize_piper_pcm(prepared, vid, pcm)) {
                g_speak_active = false;
                return false;
            }
            if (prepared.size() < 120) {
                std::lock_guard<std::mutex> lock(g_cache_mtx);
                g_pcm_cache[key] = pcm;
            }
        }

        const bool played =
            play_pcm_interruptible(pcm.samples.data(), pcm.samples.size(), pcm.sample_rate);
        g_speak_active = false;
        return played;
    } catch (const std::exception& e) {
        g_speak_active = false;
        JLOG_ERROR("piper_speak: %s", e.what());
        return false;
    }
}

void piper_stop() {
    speech_request_cancel();
    PlaySoundW(nullptr, nullptr, SND_PURGE);
    stop_playback();
}

}  // namespace jarbis::voice::native
