#pragma once

#include <optional>
#include <string>

namespace jarbis::core {

void clear_session_memory();
void record_session_action(const std::string& kind, const std::string& detail,
                           const std::string& user_text = {}, const std::string& response = {});
void record_session_exchange(const std::string& user_text, const std::string& response);

bool looks_like_session_question(const std::string& text);
std::optional<std::string> try_session_answer(const std::string& text);
std::string get_session_context_for_llm();

}  // namespace jarbis::core
