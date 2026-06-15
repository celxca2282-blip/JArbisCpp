#include "jarbis/config.hpp"
#include "jarbis/ai/personality_profiles.hpp"
#include "jarbis/core/performance_profiles.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>

#include <nlohmann/json.hpp>

namespace jarbis {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool parse_bool(const std::string& v) {
    const auto t = trim(v);
    return t == "1" || t == "true" || t == "True" || t == "yes" || t == "YES";
}

std::filesystem::path exe_dir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

// Ищем корень JArbisC++ (рядом с build/Release/jarbis.exe)
std::filesystem::path find_project_root(const std::filesystem::path& start) {
    auto p = start;
    for (int i = 0; i < 8; ++i) {
        if (std::filesystem::exists(p / "CMakeLists.txt") &&
            std::filesystem::exists(p / "include" / "jarbis")) {
            return p;
        }
        if (!p.has_parent_path() || p == p.parent_path()) {
            break;
        }
        p = p.parent_path();
    }
    return start;
}

void load_env_file(const std::filesystem::path& path, Config& cfg) {
    if (!std::filesystem::exists(path)) {
        return;
    }
    try {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#') {
                continue;
            }
            const auto pos = line.find('=');
            if (pos == std::string::npos) {
                continue;
            }
            auto key = trim(line.substr(0, pos));
            auto val = trim(line.substr(pos + 1));
            if (!val.empty() && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }

            if (key == "OPENAI_API_KEY") {
                cfg.api_key = val;
            } else if (key == "OPENROUTER_BASE_URL") {
                cfg.openrouter_base_url = val;
            } else if (key == "MODEL_NAME") {
                cfg.model_name = val;
            } else if (key == "WAKE_WORD_NAME") {
                cfg.wake_word_name = val;
            } else if (key == "WAKE_WORD_ENGINE") {
                cfg.wake_word_engine = val;
            } else if (key == "STT_MODEL_NAME") {
                cfg.stt_model_name = val;
            } else if (key == "STT_INPUT_DEVICE") {
                cfg.stt_input_device = val;
            } else if (key == "AUDIO_OUTPUT_DEVICE") {
                cfg.audio_output_device = val;
            } else if (key == "STT_FORCE_CPU") {
                cfg.stt_force_cpu = parse_bool(val);
            } else if (key == "STT_POST_ACTIVATION_DELAY_SEC") {
                cfg.stt_post_activation_delay_sec = std::stod(val);
            } else if (key == "STT_LOW_CONFIDENCE_THRESHOLD") {
                cfg.stt_low_confidence_threshold = std::stof(val);
            } else if (key == "STT_LOW_CONFIDENCE_MARGIN") {
                cfg.stt_low_confidence_margin = std::stof(val);
            } else if (key == "STT_BEAM_SIZE") {
                cfg.stt_beam_size = std::max(1, std::stoi(val));
            } else if (key == "STT_RETRY_ON_LOW_CONFIDENCE") {
                cfg.stt_retry_on_low_confidence = parse_bool(val);
            } else if (key == "STT_PROMPT_APP_LIMIT") {
                cfg.stt_prompt_app_limit = std::max(1, std::stoi(val));
            } else if (key == "STT_SILENCE_DURATION_SEC") {
                cfg.stt_silence_duration_sec = std::stod(val);
            } else if (key == "STT_ENERGY_THRESHOLD") {
                cfg.stt_energy_threshold = std::stod(val);
            } else if (key == "STT_WAIT_SPEECH_TIMEOUT_SEC") {
                cfg.stt_wait_speech_timeout_sec = std::stod(val);
            } else if (key == "STT_MAX_RECORD_DURATION_SEC") {
                cfg.stt_max_record_duration_sec = std::stod(val);
            } else if (key == "STT_USE_VAD_FILTER") {
                cfg.stt_use_vad_filter = parse_bool(val);
            } else if (key == "APP_SCAN_ON_STARTUP") {
                cfg.app_scan_on_startup = parse_bool(val);
            } else if (key == "APP_INDEX_MAX_AGE_HOURS") {
                cfg.app_index_max_age_hours = std::stod(val);
            } else if (key == "APP_SCAN_UWP") {
                cfg.app_scan_uwp = parse_bool(val);
            } else if (key == "TTS_ENGINE") {
                cfg.tts_engine = val;
            } else if (key == "PIPER_VOICE") {
                cfg.piper_voice = val;
            } else if (key == "TTS_VOICE") {
                cfg.tts_voice = val;
            } else if (key == "TTS_RATE") {
                cfg.tts_rate = val;
            } else if (key == "TTS_PITCH") {
                cfg.tts_pitch = val;
            } else if (key == "TTS_SAPI_VOICE") {
                cfg.tts_sapi_voice = val;
            } else if (key == "VOICE_BACKEND") {
                cfg.voice_backend = val;
            } else if (key == "DEBUG_TEXT_MODE") {
                cfg.debug_text_mode = parse_bool(val);
            } else if (key == "JARBIS_PYTHON_ROOT") {
                cfg.python_jarbis_root = val;
            } else if (key == "PERFORMANCE_MODE") {
                cfg.performance_mode = val;
            } else if (key == "PERSONALITY_MODE") {
                cfg.personality_mode = val;
            } else if (key == "OLLAMA_BASE_URL") {
                cfg.ollama_base_url = val;
            } else if (key == "OLLAMA_MODEL") {
                cfg.ollama_model = val;
            } else if (key == "OLLAMA_TIMEOUT_SEC") {
                cfg.ollama_timeout_sec = std::stod(val);
            } else if (key == "SHARD_HARD_OLLAMA_PROMPT") {
                cfg.shard_hard_ollama_prompt = val;
            } else if (key == "FAST_MODE" && parse_bool(val)) {
                cfg.performance_mode = "fast";
            } else if (key == "APP_FUZZY_MIN_SCORE") {
                cfg.app_fuzzy_min_score = std::stof(val);
            } else if (key == "APP_FUZZY_MIN_SCORE_MULTIWORD") {
                cfg.app_fuzzy_min_score_multiword = std::stof(val);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Не удалось прочитать .env: " << e.what() << "\n";
    }
}

void bind_data_paths(Config& c, const std::filesystem::path& py_root) {
    // Если задан Python-проект — всегда используем его data/ (общие JSON с GUI)
    auto resolve = [&](const char* name) -> std::filesystem::path {
        if (!py_root.empty()) {
            return py_root / "data" / name;
        }
        return c.data_dir / name;
    };

    c.scenarios_path = resolve("scenarios.json");
    c.apps_index_path = resolve("apps_index.json");
    c.user_apps_path = resolve("user_apps.json");
    c.user_profile_path = resolve("user_profile.json");
    c.gui_settings_path = resolve("gui_settings.json");
}

// Читает gui_settings.json в переданный Config (без вызова config() — избегаем deadlock)
void apply_gui_settings_file(Config& c) {
    try {
        if (!std::filesystem::exists(c.gui_settings_path)) {
            return;
        }
        std::ifstream in(c.gui_settings_path);
        nlohmann::json j;
        in >> j;
        if (!j.is_object()) {
            return;
        }

        // Миграция: Silero → Piper
        if (j.contains("TTS_ENGINE") && j["TTS_ENGINE"].is_string()) {
            const auto eng = j["TTS_ENGINE"].get<std::string>();
            if (eng == "silero") {
                j["TTS_ENGINE"] = "piper";
                j["PIPER_VOICE"] = "ru_RU-ruslan-medium";
                j["TTS_RATE"] = "+0%";
                j["TTS_PITCH"] = "+0Hz";
            }
        }

        auto set_str = [&](const char* key, std::string& field) {
            if (j.contains(key) && j[key].is_string()) {
                field = j[key].get<std::string>();
            }
        };
        auto set_bool = [&](const char* key, bool& field) {
            if (j.contains(key)) {
                if (j[key].is_boolean()) {
                    field = j[key].get<bool>();
                } else if (j[key].is_string()) {
                    field = parse_bool(j[key].get<std::string>());
                }
            }
        };
        auto set_float = [&](const char* key, float& field) {
            if (j.contains(key) && j[key].is_number()) {
                field = j[key].get<float>();
            } else if (j.contains(key) && j[key].is_string()) {
                field = std::stof(j[key].get<std::string>());
            }
        };
        auto set_double = [&](const char* key, double& field) {
            if (j.contains(key) && j[key].is_number()) {
                field = j[key].get<double>();
            } else if (j.contains(key) && j[key].is_string()) {
                field = std::stod(j[key].get<std::string>());
            }
        };

        set_str("WAKE_WORD_NAME", c.wake_word_name);
        set_str("WAKE_WORD_ENGINE", c.wake_word_engine);
        set_str("TTS_ENGINE", c.tts_engine);
        set_str("PIPER_VOICE", c.piper_voice);
        set_str("TTS_VOICE", c.tts_voice);
        set_str("TTS_RATE", c.tts_rate);
        set_str("TTS_PITCH", c.tts_pitch);
        set_str("STT_MODEL_NAME", c.stt_model_name);
        set_str("STT_INPUT_DEVICE", c.stt_input_device);
        set_str("MODEL_NAME", c.model_name);
        set_str("OPENAI_API_KEY", c.api_key);
        set_str("OLLAMA_BASE_URL", c.ollama_base_url);
        set_str("OLLAMA_MODEL", c.ollama_model);
        set_bool("STT_FORCE_CPU", c.stt_force_cpu);
        set_double("STT_POST_ACTIVATION_DELAY_SEC", c.stt_post_activation_delay_sec);
        set_float("STT_LOW_CONFIDENCE_THRESHOLD", c.stt_low_confidence_threshold);
        set_float("STT_LOW_CONFIDENCE_MARGIN", c.stt_low_confidence_margin);
        set_bool("shard_hard_consent", c.shard_hard_consent);
        set_bool("auto_start_assistant", c.auto_start_assistant);
        set_bool("minimize_to_tray", c.minimize_to_tray);
        set_bool("APP_SCAN_ON_STARTUP", c.app_scan_on_startup);
        set_double("APP_INDEX_MAX_AGE_HOURS", c.app_index_max_age_hours);

        if (j.contains("personality_mode") && j["personality_mode"].is_string()) {
            c.personality_mode = ai::normalize_personality(j["personality_mode"].get<std::string>());
        }
        if (j.contains("performance_mode") && j["performance_mode"].is_string()) {
            c.performance_mode = j["performance_mode"].get<std::string>();
        } else if (j.contains("fast_mode") && j["fast_mode"].get<bool>()) {
            c.performance_mode = "fast";
        }
    } catch (const std::exception& e) {
        std::cerr << "gui_settings: " << e.what() << "\n";
    }
}

}  // namespace

Config& config() {
    static Config cfg = [] {
        Config c;
        c.base_dir = find_project_root(exe_dir());
        c.data_dir = c.base_dir / "data";
        c.log_file = c.data_dir / "jarvis.log";
        c.env_path = c.base_dir / ".env";
        c.scenarios_path = c.data_dir / "scenarios.json";
        c.apps_index_path = c.data_dir / "apps_index.json";
        c.user_apps_path = c.data_dir / "user_apps.json";
        c.user_profile_path = c.data_dir / "user_profile.json";
        c.gui_settings_path = c.data_dir / "gui_settings.json";

        if (!std::filesystem::exists(c.env_path)) {
            const auto sibling = c.base_dir.parent_path() / "JArbis" / ".env";
            if (std::filesystem::exists(sibling)) {
                c.env_path = sibling;
            }
        }

        load_env_file(c.env_path, c);

        if (c.python_jarbis_root.empty()) {
            const auto sibling = c.base_dir.parent_path() / "JArbis";
            if (std::filesystem::exists(sibling / "main.py")) {
                c.python_jarbis_root = sibling;
            }
        }
        if (const char* env_root = std::getenv("JARBIS_PYTHON_ROOT")) {
            c.python_jarbis_root = env_root;
        }

        bind_data_paths(c, c.python_jarbis_root);
        apply_gui_settings_file(c);
        return c;
    }();
    return cfg;
}

bool has_api_key() {
    return !config().api_key.empty();
}

bool is_fast_mode() {
    return config().performance_mode == "fast";
}

bool uses_llm() {
    return has_api_key() && !is_fast_mode() && !ai::is_shard_hard();
}

void ensure_data_dirs() {
    try {
        std::filesystem::create_directories(config().data_dir);
        std::filesystem::create_directories(config().data_dir / "temp");
    } catch (const std::exception& e) {
        std::cerr << "Не удалось создать data/: " << e.what() << "\n";
    }
}

void load_gui_settings() {
    apply_gui_settings_file(config());
}

bool save_gui_settings(const nlohmann::json& updates) {
    try {
        auto& c = config();
        ensure_data_dirs();
        nlohmann::json j;
        if (std::filesystem::exists(c.gui_settings_path)) {
            std::ifstream in(c.gui_settings_path);
            in >> j;
        }
        if (!j.is_object()) {
            j = nlohmann::json::object();
        }
        for (auto it = updates.begin(); it != updates.end(); ++it) {
            j[it.key()] = it.value();
        }
        std::ofstream out(c.gui_settings_path);
        out << j.dump(2);
        apply_gui_settings_file(c);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "save_gui_settings: " << e.what() << "\n";
        return false;
    }
}

bool reset_gui_settings() {
    try {
        auto& c = config();
        if (std::filesystem::exists(c.gui_settings_path)) {
            std::filesystem::remove(c.gui_settings_path);
        }
        load_env_file(c.env_path, c);
        bind_data_paths(c, c.python_jarbis_root);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "reset_gui_settings: " << e.what() << "\n";
        return false;
    }
}

bool save_gui_preferences(const GuiPreferences& prefs) {
    try {
        auto& c = config();
        nlohmann::json j;
        if (std::filesystem::exists(c.gui_settings_path)) {
            std::ifstream in(c.gui_settings_path);
            in >> j;
        }
        if (!j.is_object()) {
            j = nlohmann::json::object();
        }
        j["shard_hard_consent"] = prefs.shard_hard_consent;
        j["auto_start_assistant"] = prefs.auto_start_assistant;
        j["minimize_to_tray"] = prefs.minimize_to_tray;
        if (!prefs.personality_mode.empty()) {
            j["personality_mode"] = prefs.personality_mode;
        }
        if (!config().performance_mode.empty()) {
            j["performance_mode"] = config().performance_mode;
        }
        std::ofstream out(c.gui_settings_path);
        out << j.dump(2);
        c.shard_hard_consent = prefs.shard_hard_consent;
        c.auto_start_assistant = prefs.auto_start_assistant;
        c.minimize_to_tray = prefs.minimize_to_tray;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "save_gui_preferences: " << e.what() << "\n";
        return false;
    }
}

bool update_env_key(const std::string& key, const std::string& value) {
    try {
        auto& c = config();
        const auto env_path = c.env_path;
        std::vector<std::string> lines;
        bool found = false;
        if (std::filesystem::exists(env_path)) {
            std::ifstream in(env_path);
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind(key + "=", 0) == 0) {
                    lines.push_back(key + "=" + value);
                    found = true;
                } else {
                    lines.push_back(line);
                }
            }
        }
        if (!found) {
            lines.push_back(key + "=" + value);
        }
        std::ofstream out(env_path);
        for (size_t i = 0; i < lines.size(); ++i) {
            out << lines[i];
            if (i + 1 < lines.size()) {
                out << '\n';
            }
        }
        c.stt_input_device = (key == "STT_INPUT_DEVICE") ? value : c.stt_input_device;
        c.audio_output_device = (key == "AUDIO_OUTPUT_DEVICE") ? value : c.audio_output_device;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "update_env_key: " << e.what() << "\n";
        return false;
    }
}

void reload_config() {
    try {
        auto& c = config();
        load_env_file(c.env_path, c);
        bind_data_paths(c, c.python_jarbis_root);
        apply_gui_settings_file(c);
        // Профиль STT (QUALITY/FAST/HARD) — как в Python performance_profiles
        for (const auto& [key, val] : core::stt_env_overrides(c.performance_mode, c.stt_model_name)) {
            if (key == "STT_MODEL_NAME") {
                c.stt_model_name = val;
            } else if (key == "STT_FORCE_CPU") {
                c.stt_force_cpu = parse_bool(val);
            } else if (key == "STT_RETRY_ON_LOW_CONFIDENCE") {
                c.stt_retry_on_low_confidence = parse_bool(val);
            } else if (key == "STT_MAX_RECORD_DURATION_SEC") {
                c.stt_max_record_duration_sec = std::stod(val);
            } else if (key == "STT_SILENCE_DURATION_SEC") {
                c.stt_silence_duration_sec = std::stod(val);
            } else if (key == "STT_POST_ACTIVATION_DELAY_SEC") {
                c.stt_post_activation_delay_sec = std::stod(val);
            } else if (key == "STT_LOW_CONFIDENCE_THRESHOLD") {
                c.stt_low_confidence_threshold = std::stof(val);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "reload_config: " << e.what() << "\n";
    }
}

}  // namespace jarbis
