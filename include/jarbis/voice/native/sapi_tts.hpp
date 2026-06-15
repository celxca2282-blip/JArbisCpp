#pragma once

#include <string>

namespace jarbis::voice::native {

// Windows SAPI — встроенный TTS без Python
bool sapi_available();
bool sapi_speak(const std::string& text);
void sapi_stop();

}  // namespace jarbis::voice::native
