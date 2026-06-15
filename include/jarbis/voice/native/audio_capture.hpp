#pragma once

#include "jarbis/voice/voice_bridge.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace jarbis::voice::native {

using LevelCallback = jarbis::voice::LevelCallback;

// Список микрофонов (waveIn)
std::vector<MicDevice> list_capture_devices();

// Запись PCM float mono 16 kHz (длительность в секундах)
bool record_pcm(float seconds, std::vector<float>& out_pcm, LevelCallback on_level = nullptr,
                const std::string& device_id = {});

// Запись до тишины после первого звука (wake / команда)
bool record_until_silence(std::vector<float>& out_pcm, float max_sec, float silence_sec,
                          LevelCallback on_level = nullptr, const std::string& device_id = {});

// Короткий двойной бип после wake word (как в Python JArbis)
void play_activation_sound();

// Остановить воспроизведение PCM/WAV
// Воспроизведение mono PCM int16 с прерыванием (Piper output_raw)
bool play_pcm_interruptible(const int16_t* samples, size_t count, int sample_rate);

void stop_playback();

// Прерывает текущую запись с микрофона (для кнопки «Стоп»)
void request_capture_abort();
void clear_capture_abort();

}  // namespace jarbis::voice::native
