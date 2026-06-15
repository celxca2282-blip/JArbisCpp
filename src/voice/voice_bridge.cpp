#include "jarbis/voice/voice_bridge.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/voice/voice_preset_utils.hpp"

#ifdef JARBIS_NATIVE_VOICE
#include "jarbis/voice/native/audio_capture.hpp"
#include "jarbis/voice/native/native_voice.hpp"
#include "jarbis/voice/native/piper_tts.hpp"
#include "jarbis/voice/native/sapi_tts.hpp"
#include "jarbis/voice/native/vosk_wake.hpp"
#include "jarbis/voice/native/whisper_stt.hpp"
#endif

#include <windows.h>
#include <mmsystem.h>

#pragma comment(lib, "winmm.lib")

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace jarbis::voice {

namespace {

std::filesystem::path helper_script() {
    const auto local_script = config().base_dir / "scripts" / "voice_helper.py";
    if (std::filesystem::exists(local_script)) {
        return local_script;
    }
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const auto exe_scripts = std::filesystem::path(buf).parent_path() / "scripts" / "voice_helper.py";
    if (std::filesystem::exists(exe_scripts)) {
        return exe_scripts;
    }
    return config().base_dir / "scripts" / "voice_helper.py";
}

#ifdef JARBIS_NATIVE_VOICE
bool use_native_backend() {
    const auto& mode = config().voice_backend;
    if (mode == "python") {
        return false;
    }
    if (mode == "native") {
        return native::is_available();
    }
    // auto: нативный приоритетнее Python
    return native::is_available();
}

bool python_voice_available() {
    return !config().python_jarbis_root.empty() && std::filesystem::exists(helper_script());
}
#else
bool use_native_backend() {
    return false;
}
bool python_voice_available() {
    return !config().python_jarbis_root.empty() && std::filesystem::exists(helper_script());
}
#endif

// Читает stderr Python и вызывает on_level для JSON {"level": 0.5}
void stderr_level_reader(HANDLE pipe, LevelCallback on_level, std::atomic<bool>& done) {
    if (!on_level) {
        return;
    }
    std::string line;
    char ch = '\0';
    DWORD read = 0;
    while (!done.load() && ReadFile(pipe, &ch, 1, &read, nullptr) && read == 1) {
        if (ch == '\n' || ch == '\r') {
            if (line.empty()) {
                continue;
            }
            try {
                const auto j = nlohmann::json::parse(line);
                if (j.contains("level")) {
                    on_level(j["level"].get<float>());
                }
            } catch (...) {
            }
            line.clear();
        } else {
            line += ch;
        }
    }
}

struct ProcessOutput {
    std::string stdout_text;
    DWORD exit_code = 1;
};

// Запускает voice_helper.py и собирает stdout + уровни с stderr
ProcessOutput run_python_process(const std::string& mode_args, LevelCallback on_level, DWORD timeout_ms) {
    ProcessOutput result;
    const auto& root = config().python_jarbis_root;
    if (root.empty()) {
        return result;
    }

    std::ostringstream cmd;
    cmd << "python \"" << helper_script().string() << "\" " << mode_args;
    cmd << " --root \"" << root.string() << "\"";

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;
    HANDLE stderr_read = nullptr;
    HANDLE stderr_write = nullptr;
    if (!CreatePipe(&stdout_read, &stdout_write, &sa, 0) ||
        !CreatePipe(&stderr_read, &stderr_write, &sa, 0)) {
        return result;
    }
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stderr_read, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = stdout_write;
    si.hStdError = stderr_write;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    std::string command = cmd.str();
    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi)) {
        CloseHandle(stdout_read);
        CloseHandle(stdout_write);
        CloseHandle(stderr_read);
        CloseHandle(stderr_write);
        return result;
    }
    CloseHandle(stdout_write);
    CloseHandle(stderr_write);

    std::atomic<bool> stderr_done{false};
    std::thread err_thread;
    if (on_level) {
        err_thread = std::thread([&]() { stderr_level_reader(stderr_read, on_level, stderr_done); });
    }

    char buf[4096];
    DWORD nbytes = 0;
    while (ReadFile(stdout_read, buf, sizeof(buf) - 1, &nbytes, nullptr) && nbytes > 0) {
        buf[nbytes] = '\0';
        result.stdout_text += buf;
    }

    WaitForSingleObject(pi.hProcess, timeout_ms);
    GetExitCodeProcess(pi.hProcess, &result.exit_code);

    stderr_done = true;
    if (err_thread.joinable()) {
        err_thread.join();
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(stdout_read);
    CloseHandle(stderr_read);
    return result;
}

std::string trim_output(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    const auto start = s.find_first_not_of(" \t\n\r");
    if (start == std::string::npos) {
        return {};
    }
    const auto end = s.find_last_not_of(" \t\n\r");
    return s.substr(start, end - start + 1);
}

// Разбирает stdout listen/mic_test: JSON или plain text
std::optional<VoiceResult> parse_voice_output(const std::string& raw) {
    const auto trimmed = trim_output(raw);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    try {
        const auto j = nlohmann::json::parse(trimmed);
        if (j.contains("text")) {
            VoiceResult r;
            r.text = j["text"].get<std::string>();
            if (j.contains("logprob") && !j["logprob"].is_null()) {
                r.logprob = j["logprob"].get<float>();
            }
            r.ok = !r.text.empty();
            return r;
        }
    } catch (...) {
    }
    VoiceResult r;
    r.text = trimmed;
    r.ok = true;
    return r;
}

}  // namespace

bool is_voice_available() {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::init();
    }
#endif
    return python_voice_available();
}

std::string active_backend_label() {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::backend_label();
    }
#endif
    if (python_voice_available()) {
        return "python (JArbis)";
    }
    return "unavailable";
}

std::optional<VoiceResult> listen_once(LevelCallback on_level) {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::listen_once(on_level);
    }
#endif
    if (!python_voice_available()) {
        return std::nullopt;
    }
    try {
        const auto out = run_python_process("listen --stream-levels", on_level, 120000);
        if (auto parsed = parse_voice_output(out.stdout_text)) {
            if (parsed->text.empty()) {
                return std::nullopt;
            }
            return *parsed;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<VoiceResult> mic_test(LevelCallback on_level) {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::mic_test(on_level);
    }
#endif
    if (!python_voice_available()) {
        return std::nullopt;
    }
    try {
        const auto out = run_python_process("mic_test", on_level, 60000);
        if (auto parsed = parse_voice_output(out.stdout_text)) {
            return *parsed;
        }
        VoiceResult r;
        r.ok = false;
        return r;
    } catch (...) {
        return std::nullopt;
    }
}

bool speak(const std::string& text) {
    if (text.empty()) {
        return false;
    }
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::speak(text);
    }
#endif
    if (!python_voice_available()) {
        return false;
    }
    try {
        const auto tmp = config().data_dir / "temp" / "tts_request.txt";
        std::filesystem::create_directories(tmp.parent_path());
        {
            std::ofstream out(tmp, std::ios::binary);
            out << text;
        }
        run_python_process("speak --text-file \"" + tmp.string() + "\"", nullptr, 120000);
        return true;
    } catch (...) {
        return false;
    }
}

void stop_speech() {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        native::request_wake_stop();
        native::request_capture_abort();
        native::stop_playback();
        native::piper_stop();
        native::sapi_stop();
        return;
    }
#endif
    PlaySoundW(nullptr, nullptr, SND_PURGE);
}

std::vector<VoicePreset> list_voice_presets() {
    std::vector<VoicePreset> list;
    const auto& backend_mode = config().voice_backend;
#ifdef JARBIS_NATIVE_VOICE
    if (backend_mode == "native" || (backend_mode != "python" && use_native_backend())) {
        return native::list_voice_presets();
    }
#else
    if (backend_mode == "native") {
        return list;
    }
#endif
    if (!python_voice_available()) {
        return list;
    }
    try {
        const auto out = run_python_process("list_voices", nullptr, 30000);
        const auto trimmed = trim_output(out.stdout_text);
        if (trimmed.empty()) {
            return list;
        }
        const auto j = nlohmann::json::parse(trimmed);
        if (!j.contains("presets")) {
            return list;
        }
        for (const auto& item : j["presets"]) {
            VoicePreset p;
            p.id = item.value("id", "");
            p.label = item.value("label", "");
            p.engine = item.value("engine", "piper");
            p.piper_voice = item.value("piper_voice", "");
            p.tts_voice = item.value("tts_voice", "");
            p.tts_rate = item.value("tts_rate", "+0%");
            p.tts_pitch = item.value("tts_pitch", "+0Hz");
            p.offline = item.value("offline", false);
            p.downloaded = item.value("downloaded", false);
            if (!p.id.empty() && !p.label.empty()) {
                list.push_back(std::move(p));
            }
        }
    } catch (const std::exception& e) {
        JLOG_WARN("list_voice_presets: %s", e.what());
    }
    return list;
}

bool preview_voice_preset(const std::string& preset_id) {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::preview_voice_preset(preset_id);
    }
#endif
    if (!python_voice_available() || preset_id.empty()) {
        return false;
    }
    try {
        const auto out =
            run_python_process("preview_voice --preset-id \"" + preset_id + "\"", nullptr, 120000);
        return out.exit_code == 0;
    } catch (...) {
        return false;
    }
}

bool download_piper_voice(const std::string& piper_voice_id) {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::download_piper_voice(piper_voice_id);
    }
#endif
    if (!python_voice_available() || piper_voice_id.empty()) {
        return false;
    }
    try {
        const auto out =
            run_python_process("download_voice --voice-id \"" + piper_voice_id + "\"", nullptr, 600000);
        if (out.stdout_text.empty()) {
            return false;
        }
        const auto j = nlohmann::json::parse(trim_output(out.stdout_text));
        return j.value("ok", false);
    } catch (...) {
        return false;
    }
}

bool reload_voice_runtime() {
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        jarbis::reload_config();
        return native::reload_runtime();
    }
#endif
    if (!python_voice_available()) {
        return false;
    }
    try {
        const auto out = run_python_process("reload_voice", nullptr, 180000);
        return out.exit_code == 0;
    } catch (...) {
        return false;
    }
}

std::vector<MicDevice> list_input_devices() {
    std::vector<MicDevice> list;
#ifdef JARBIS_NATIVE_VOICE
    if (use_native_backend()) {
        return native::list_input_devices();
    }
#endif
    if (!python_voice_available()) {
        list.push_back({"", "По умолчанию"});
        return list;
    }
    try {
        const auto out = run_python_process("list_mics", nullptr, 30000);
        const auto trimmed = trim_output(out.stdout_text);
        if (trimmed.empty()) {
            list.push_back({"", "По умолчанию"});
            return list;
        }
        const auto j = nlohmann::json::parse(trimmed);
        for (const auto& item : j) {
            MicDevice d;
            d.id = item.value("id", "");
            d.label = item.value("label", "");
            if (!d.label.empty()) {
                list.push_back(std::move(d));
            }
        }
    } catch (const std::exception& e) {
        JLOG_WARN("list_input_devices: %s", e.what());
        list.push_back({"", "По умолчанию"});
    }
    if (list.empty()) {
        list.push_back({"", "По умолчанию"});
    }
    return list;
}

bool uses_native_voice() {
#ifdef JARBIS_NATIVE_VOICE
    return use_native_backend();
#else
    return false;
#endif
}

std::string whisper_model_status_text() {
#ifdef JARBIS_NATIVE_VOICE
    try {
        const auto path = native::resolve_whisper_model_path();
        if (!std::filesystem::exists(path)) {
            return "Whisper: не скачан (scripts\\download_voice_deps.ps1)";
        }
        const auto mb = std::filesystem::file_size(path) / (1024 * 1024);
        const auto device = native::whisper_compute_label();
        return "Whisper: " + path.filename().string() + " (" + std::to_string(mb) + " MB, " + device + ")";
    } catch (...) {
        return "Whisper: ошибка проверки";
    }
#else
    return "Whisper: нативный STT не собран";
#endif
}

}  // namespace jarbis::voice
