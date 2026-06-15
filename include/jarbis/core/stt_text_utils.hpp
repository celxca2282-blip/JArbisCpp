#pragma once

#include <optional>
#include <string>

namespace jarbis::core {

// Нормализует текст после STT (исправляет типичные ошибки Whisper)
std::string normalize_stt_text(const std::string& text);

// Похож ли текст на галлюцинацию из initial_prompt Whisper
bool is_prompt_hallucination(const std::string& text);

// Бессмысленный результат STT (шум без команд)
bool is_garbage_stt(const std::string& text, const std::optional<std::string>& fuzzy_command = std::nullopt);

// Похоже ли фраза на запрос открыть приложение
bool looks_like_launch_intent(const std::string& text);
bool is_launch_intent(const std::string& text);

// Глаголы закрытия/сворачивания окон
bool has_close_verb(const std::string& text);
bool has_minimize_verb(const std::string& text);

// Проверяет уверенность Whisper и качество текста
bool is_confidence_acceptable(float avg_logprob);
bool is_unreliable_stt(const std::string& text, std::optional<float> avg_logprob);

}  // namespace jarbis::core
