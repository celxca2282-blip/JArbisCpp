#pragma once

#include <optional>
#include <string>
#include <vector>

namespace jarbis::ai {

struct ChatMessage {
    std::string role;
    std::string content;
};

// Запрос к OpenRouter (chat/completions)
class LlmClient {
public:
    std::string chat(const std::vector<ChatMessage>& messages);
    void clear_history();
    const std::vector<ChatMessage>& history() const { return history_; }

private:
    std::vector<ChatMessage> history_;
    std::string build_system_prompt() const;
};

std::string friendly_llm_error();

}  // namespace jarbis::ai
