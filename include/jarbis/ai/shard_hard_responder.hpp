#pragma once

#include <string>

namespace jarbis::ai {

// Ответ shard_hard: пул фраз + опционально Ollama (без OpenRouter)
std::string shard_hard_respond(const std::string& user_text, const std::string* local_result = nullptr,
                               bool local_failed = false);

std::string shard_hard_startup_line();
bool shard_hard_pool_is_empty();

}  // namespace jarbis::ai
