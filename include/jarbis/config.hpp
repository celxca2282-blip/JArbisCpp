#pragma once

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

namespace jarbis {

struct GuiPreferences {
    bool shard_hard_consent = false;
    bool auto_start_assistant = true;
    bool minimize_to_tray = true;
    std::string personality_mode;
};

struct Config {
    std::filesystem::path base_dir;
    std::filesystem::path data_dir;
    std::filesystem::path log_file;
    std::filesystem::path env_path;
    std::filesystem::path scenarios_path;
    std::filesystem::path apps_index_path;
    std::filesystem::path user_apps_path;
    std::filesystem::path user_profile_path;
    std::filesystem::path gui_settings_path;
    std::filesystem::path python_jarbis_root;

    std::string version = "1.0.0-cpp.36";
    std::string api_key;
    std::string openrouter_base_url = "https://openrouter.ai/api/v1";
    std::string model_name = "deepseek/deepseek-chat";
    std::string wake_word_name = "джарвис";
    std::string wake_word_engine = "vosk";
    bool debug_text_mode = true;

    // STT / TTS (через Python-мост)
    std::string stt_model_name = "medium";
    std::string stt_input_device;
    std::string audio_output_device;
    bool stt_force_cpu = false;
    double stt_post_activation_delay_sec = 0.35;
    float stt_low_confidence_threshold = -0.82f;
    float stt_low_confidence_margin = 0.06f;
    int stt_beam_size = 3;
    bool stt_retry_on_low_confidence = false;
    int stt_prompt_app_limit = 40;
    double stt_silence_duration_sec = 1.0;
    double stt_energy_threshold = 0.008;
    double stt_wait_speech_timeout_sec = 4.0;
    double stt_max_record_duration_sec = 12.0;
    bool stt_use_vad_filter = true;

    std::string tts_engine = "piper";
    std::string piper_voice = "ru_RU-ruslan-medium";
    std::string tts_voice = "ru-RU-DmitryNeural";
    std::string tts_rate = "+0%";
    std::string tts_pitch = "+0Hz";
    std::string tts_sapi_voice;

    // fast | quality | hard
    std::string performance_mode = "quality";
    // normal | shard_soft | shard_hard
    std::string personality_mode = "normal";
    bool shard_hard_consent = false;
    bool auto_start_assistant = true;
    bool minimize_to_tray = true;

    // Ollama — только для shard_hard
    std::string ollama_base_url = "http://127.0.0.1:11434";
    std::string ollama_model;
    double ollama_timeout_sec = 45.0;
    std::string shard_hard_ollama_prompt =
        "Ты грубый локальный голосовой ассистент. Отвечай 1–2 короткими предложениями на русском. "
        "Без OpenRouter. Пользователь сам включил режим 18+.";

    float app_fuzzy_min_score = 0.6f;
    float app_fuzzy_min_score_multiword = 0.72f;

    bool app_scan_on_startup = true;
    double app_index_max_age_hours = 24.0;
    bool app_scan_uwp = true;

    // auto | native | python — голосовой бэкенд
    std::string voice_backend = "auto";
};

Config& config();
bool has_api_key();
bool is_fast_mode();
bool uses_llm();
void ensure_data_dirs();
void reload_config();
bool update_env_key(const std::string& key, const std::string& value);
void load_gui_settings();
bool save_gui_settings(const nlohmann::json& updates);
bool reset_gui_settings();
bool save_gui_preferences(const GuiPreferences& prefs);

}  // namespace jarbis
