#pragma once

namespace jarbis::voice {

struct VoicePreset;

// Edge и онлайн-пресеты — только Python; Piper/SAPI работают нативно
bool preset_needs_python(const VoicePreset& preset);

}  // namespace jarbis::voice
