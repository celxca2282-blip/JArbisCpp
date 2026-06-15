#include "jarbis/voice/voice_preset_utils.hpp"
#include "jarbis/voice/voice_bridge.hpp"

namespace jarbis::voice {

bool preset_needs_python(const VoicePreset& preset) {
    if (preset.engine == "edge") {
        return true;
    }
    if (preset.engine == "piper" || preset.engine == "sapi") {
        return false;
    }
    return !preset.offline;
}

}  // namespace jarbis::voice
