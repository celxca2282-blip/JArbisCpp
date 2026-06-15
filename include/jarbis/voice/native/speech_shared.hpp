#pragma once

#include <atomic>

namespace jarbis::voice::native {

// Общий флаг прерывания озвучки (Piper / SAPI)
inline std::atomic<bool>& speech_cancel_flag() {
    static std::atomic<bool> flag{false};
    return flag;
}

inline void speech_request_cancel() {
    speech_cancel_flag() = true;
}

inline void speech_clear_cancel() {
    speech_cancel_flag() = false;
}

}  // namespace jarbis::voice::native
