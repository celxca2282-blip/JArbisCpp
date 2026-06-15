#pragma once

#include <string>

namespace jarbis::core {

class AssistantEngine {
public:
    AssistantEngine();
    ~AssistantEngine();

    std::string process_text(const std::string& text);
    void run_voice_loop();
    void run_text_loop();
    void clear_history();

    bool is_pending_lock_confirm() const;
    void clear_pending_lock_confirm();

private:
    class Impl;
    Impl* impl_;
};

}  // namespace jarbis::core
