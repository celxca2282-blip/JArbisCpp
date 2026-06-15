#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace jarbis::voice::native {

// Инициализация whisper.cpp (модель ggml-*.bin)
bool whisper_init(const std::filesystem::path& model_path);
void whisper_shutdown();
bool whisper_ready();

// Распознавание PCM float mono 16 kHz
std::string whisper_transcribe(const std::vector<float>& pcm, std::optional<float>* avg_logprob = nullptr);

// Собирает initial_prompt с wake-word и топом приложений
std::string build_whisper_initial_prompt();

// Перезагрузка модели при смене STT_MODEL_NAME
bool whisper_reload();

std::filesystem::path resolve_whisper_model_path();

// Подпись устройства STT: CPU / CUDA GPU
std::string whisper_compute_label();

}  // namespace jarbis::voice::native
