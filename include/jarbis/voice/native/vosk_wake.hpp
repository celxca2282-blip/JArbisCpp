#pragma once

#include <functional>
#include <string>

namespace jarbis::voice::native {

using LevelCallback = std::function<void(float)>;

bool vosk_wake_available();
bool vosk_wake_init();
void vosk_wake_shutdown();

// Блокируется до wake-word или stop (возвращает false при прерывании)
bool wait_for_wake_word(LevelCallback on_level = nullptr, const std::string& device_id = {});

void request_wake_stop();
void clear_wake_stop();

}  // namespace jarbis::voice::native
