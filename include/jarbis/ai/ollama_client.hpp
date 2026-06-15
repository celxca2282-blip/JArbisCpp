#pragma once

#include <string>

namespace jarbis::ai {

// Ollama доступен, если заданы base URL и модель
bool ollama_is_available();

// Локальный чат через POST /api/chat (только shard_hard)
std::string ollama_chat(const std::string& user_text, const std::string& system_prompt = {});

}  // namespace jarbis::ai
