#include "jarbis/voice/native/audio_capture.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"

#include "jarbis/voice/native/speech_shared.hpp"

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace jarbis::voice::native {

std::atomic<bool> g_capture_abort{false};

void request_capture_abort() {
    g_capture_abort = true;
}

void clear_capture_abort() {
    g_capture_abort = false;
}

namespace {

constexpr int kSampleRate = 16000;
constexpr int kChannels = 1;
constexpr int kBits = 16;

struct CaptureState {
    std::vector<int16_t> samples;
    std::mutex mutex;
    LevelCallback on_level;
    std::atomic<bool> done{false};
};

void CALLBACK wave_in_cb(HWAVEIN /*hwi*/, UINT msg, DWORD_PTR instance, DWORD_PTR /*param1*/,
                         DWORD_PTR /*param2*/) {
    if (msg != WIM_DATA || instance == 0) {
        return;
    }
    auto* st = reinterpret_cast<CaptureState*>(instance);
    // Буфер обрабатывается в record_pcm после waveInReset
}

UINT pick_device_id(const std::string& device_id) {
    if (device_id.empty()) {
        return WAVE_MAPPER;
    }
    try {
        const unsigned idx = static_cast<unsigned>(std::stoul(device_id));
        if (idx < waveInGetNumDevs()) {
            return idx;
        }
    } catch (...) {
    }
    return WAVE_MAPPER;
}

float rms_level(const int16_t* data, size_t count, float norm_mul) {
    if (count == 0) {
        return 0.f;
    }
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double v = static_cast<double>(data[i]) / 32768.0;
        sum += v * v;
    }
    const double rms = std::sqrt(sum / static_cast<double>(count));
    return static_cast<float>(std::min(1.0, rms * norm_mul));
}

void pcm16_to_float(const std::vector<int16_t>& in, std::vector<float>& out) {
    out.resize(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        out[i] = static_cast<float>(in[i]) / 32768.f;
    }
}

// Запись с waveIn (блокирующий цикл)
bool record_wave_in(float seconds, std::vector<int16_t>& out_pcm, LevelCallback on_level,
                    const std::string& device_id) {
    const int total_samples = static_cast<int>(seconds * kSampleRate);
    if (total_samples <= 0) {
        return false;
    }

    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = static_cast<WORD>(kChannels);
    fmt.nSamplesPerSec = kSampleRate;
    fmt.wBitsPerSample = static_cast<WORD>(kBits);
    fmt.nBlockAlign = fmt.nChannels * fmt.wBitsPerSample / 8;
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

    HWAVEIN hwi = nullptr;
    const UINT dev = pick_device_id(device_id);
    if (waveInOpen(&hwi, dev, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        JLOG_ERROR("waveInOpen failed");
        return false;
    }

    constexpr int kChunkSamples = 3200;  // 200 ms
  const int buf_bytes = kChunkSamples * static_cast<int>(fmt.nBlockAlign);
    std::vector<WAVEHDR> headers(4);
    std::vector<std::vector<char>> bufs(headers.size());
    for (size_t i = 0; i < headers.size(); ++i) {
        bufs[i].resize(buf_bytes);
        headers[i].lpData = bufs[i].data();
        headers[i].dwBufferLength = buf_bytes;
        waveInPrepareHeader(hwi, &headers[i], sizeof(WAVEHDR));
        waveInAddBuffer(hwi, &headers[i], sizeof(WAVEHDR));
    }

    waveInStart(hwi);
    out_pcm.clear();
    out_pcm.reserve(static_cast<size_t>(total_samples));

    while (static_cast<int>(out_pcm.size()) < total_samples) {
        if (g_capture_abort.load()) {
            break;
        }
        bool got = false;
        for (auto& hdr : headers) {
            if (hdr.dwFlags & WHDR_DONE) {
                const auto* samples = reinterpret_cast<const int16_t*>(hdr.lpData);
                const size_t count = hdr.dwBytesRecorded / fmt.nBlockAlign;
                out_pcm.insert(out_pcm.end(), samples, samples + count);
                if (on_level) {
                    on_level(rms_level(samples, count, 4.f));
                }
                waveInUnprepareHeader(hwi, &hdr, sizeof(WAVEHDR));
                waveInPrepareHeader(hwi, &hdr, sizeof(WAVEHDR));
                waveInAddBuffer(hwi, &hdr, sizeof(WAVEHDR));
                got = true;
            }
        }
        if (!got) {
            Sleep(10);
        }
    }

    waveInStop(hwi);
    waveInReset(hwi);
    for (auto& hdr : headers) {
        waveInUnprepareHeader(hwi, &hdr, sizeof(WAVEHDR));
    }
    waveInClose(hwi);
    if (on_level) {
        on_level(0.f);
    }
    return !out_pcm.empty();
}

}  // namespace

std::vector<MicDevice> list_capture_devices() {
    std::vector<MicDevice> list;
    list.push_back({"", "По умолчанию"});
    const UINT n = waveInGetNumDevs();
    for (UINT i = 0; i < n; ++i) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            continue;
        }
        char id_buf[16];
        snprintf(id_buf, sizeof(id_buf), "%u", i);
        MicDevice d;
        d.id = id_buf;
        const int len = WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, nullptr, 0, nullptr, nullptr);
        if (len > 1) {
            d.label.resize(static_cast<size_t>(len - 1));
            WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, d.label.data(), len, nullptr, nullptr);
        }
        if (!d.label.empty()) {
            list.push_back(std::move(d));
        }
    }
    return list;
}

bool record_pcm(float seconds, std::vector<float>& out_pcm, LevelCallback on_level,
                const std::string& device_id) {
    try {
        std::vector<int16_t> pcm16;
        if (!record_wave_in(seconds, pcm16, on_level, device_id)) {
            return false;
        }
        pcm16_to_float(pcm16, out_pcm);
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("record_pcm: %s", e.what());
        return false;
    }
}

bool record_until_silence(std::vector<float>& out_pcm, float max_sec, float silence_sec,
                          LevelCallback on_level, const std::string& device_id) {
    try {
        const auto& cfg = config();
        if (max_sec <= 0.f) {
            max_sec = static_cast<float>(cfg.stt_max_record_duration_sec);
        }
        if (silence_sec <= 0.f) {
            silence_sec = static_cast<float>(cfg.stt_silence_duration_sec);
        }
        const float energy_thr = static_cast<float>(cfg.stt_energy_threshold);
        const float wait_timeout = static_cast<float>(cfg.stt_wait_speech_timeout_sec);
        const float level_norm = std::max(1.f, energy_thr * 4.f);
        constexpr int kFrameSamples = 480;  // 30 ms @ 16 kHz

        std::vector<int16_t> pcm16;
        const int max_samples = static_cast<int>(max_sec * kSampleRate);
        const int silence_samples = static_cast<int>(silence_sec * kSampleRate);
        const int wait_samples = static_cast<int>(wait_timeout * kSampleRate);
        const int min_samples = static_cast<int>(0.3 * kSampleRate);

        WAVEFORMATEX fmt{};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = 1;
        fmt.nSamplesPerSec = kSampleRate;
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = 2;
        fmt.nAvgBytesPerSec = kSampleRate * 2;

        HWAVEIN hwi = nullptr;
        if (waveInOpen(&hwi, pick_device_id(device_id), &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            return false;
        }

        WAVEHDR hdr{};
        std::vector<char> buf(kFrameSamples * 2);
        hdr.lpData = buf.data();
        hdr.dwBufferLength = static_cast<DWORD>(buf.size());
        waveInPrepareHeader(hwi, &hdr, sizeof(hdr));
        waveInAddBuffer(hwi, &hdr, sizeof(hdr));
        waveInStart(hwi);

        int silent_run = 0;
        int pre_speech_samples = 0;
        bool speech_started = false;

        while (static_cast<int>(pcm16.size()) < max_samples) {
            if (g_capture_abort.load()) {
                break;
            }
            if (hdr.dwFlags & WHDR_DONE) {
                const auto* samples = reinterpret_cast<const int16_t*>(hdr.lpData);
                const size_t count = hdr.dwBytesRecorded / 2;
                const float lvl = rms_level(samples, count, level_norm);
                if (on_level) {
                    on_level(lvl);
                }
                if (lvl > energy_thr) {
                    speech_started = true;
                    silent_run = 0;
                } else if (speech_started) {
                    silent_run += static_cast<int>(count);
                } else {
                    pre_speech_samples += static_cast<int>(count);
                    if (pre_speech_samples >= wait_samples) {
                        JLOG_INFO("Таймаут: речь не началась");
                        break;
                    }
                }
                pcm16.insert(pcm16.end(), samples, samples + count);
                waveInUnprepareHeader(hwi, &hdr, sizeof(hdr));
                waveInPrepareHeader(hwi, &hdr, sizeof(hdr));
                waveInAddBuffer(hwi, &hdr, sizeof(hdr));
                if (speech_started && silent_run >= silence_samples) {
                    break;
                }
            } else {
                Sleep(5);
            }
        }

        waveInStop(hwi);
        waveInReset(hwi);
        waveInUnprepareHeader(hwi, &hdr, sizeof(hdr));
        waveInClose(hwi);
        if (on_level) {
            on_level(0.f);
        }
        pcm16_to_float(pcm16, out_pcm);
        if (!speech_started || static_cast<int>(pcm16.size()) < min_samples) {
            return false;
        }
        return !out_pcm.empty();
    } catch (...) {
        return false;
    }
}

namespace {

std::atomic<bool> g_playback_cancel{false};

// Генерирует синусоидальный тон (моно int16)
std::vector<int16_t> make_tone(int freq_hz, float duration_sec, int sample_rate) {
    const size_t count = static_cast<size_t>(sample_rate * duration_sec);
    std::vector<int16_t> out(count);
    for (size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sample_rate);
        const float v = 0.45f * std::sin(6.2831853f * static_cast<float>(freq_hz) * t);
        out[i] = static_cast<int16_t>(std::clamp(v * 32767.f, -32767.f, 32767.f));
    }
    return out;
}

// Блокирующее воспроизведение моно PCM 16 kHz
void play_pcm_blocking(const std::vector<int16_t>& pcm) {
    if (pcm.empty()) {
        return;
    }
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 1;
    fmt.nSamplesPerSec = kSampleRate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 2;
    fmt.nAvgBytesPerSec = kSampleRate * 2;

    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        return;
    }

    WAVEHDR hdr{};
    std::vector<char> buf(pcm.size() * 2);
    std::memcpy(buf.data(), pcm.data(), buf.size());
    hdr.lpData = buf.data();
    hdr.dwBufferLength = static_cast<DWORD>(buf.size());
    waveOutPrepareHeader(hwo, &hdr, sizeof(hdr));
    waveOutWrite(hwo, &hdr, sizeof(hdr));

    while (!(hdr.dwFlags & WHDR_DONE) && !g_playback_cancel.load()) {
        Sleep(5);
    }
    waveOutReset(hwo);
    waveOutUnprepareHeader(hwo, &hdr, sizeof(hdr));
    waveOutClose(hwo);
}

}  // namespace

void play_activation_sound() {
    try {
        g_playback_cancel = false;
        auto first = make_tone(1000, 0.08f, kSampleRate);
        const size_t pause_samples = static_cast<size_t>(kSampleRate * 0.05f);
        auto second = make_tone(1300, 0.08f, kSampleRate);
        std::vector<int16_t> pcm;
        pcm.reserve(first.size() + pause_samples + second.size());
        pcm.insert(pcm.end(), first.begin(), first.end());
        pcm.insert(pcm.end(), pause_samples, 0);
        pcm.insert(pcm.end(), second.begin(), second.end());
        play_pcm_blocking(pcm);
        JLOG_INFO("Сигнал активации воспроизведён");
    } catch (const std::exception& e) {
        JLOG_WARN("play_activation_sound: %s", e.what());
    }
}

void stop_playback() {
    g_playback_cancel = true;
    PlaySoundW(nullptr, nullptr, SND_PURGE);
}

bool play_pcm_interruptible(const int16_t* samples, size_t count, int sample_rate) {
    if (!samples || count == 0 || sample_rate <= 0) {
        return false;
    }
    try {
        g_playback_cancel = false;
        WAVEFORMATEX fmt{};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = 1;
        fmt.nSamplesPerSec = static_cast<DWORD>(sample_rate);
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = 2;
        fmt.nAvgBytesPerSec = static_cast<DWORD>(sample_rate * 2);

        HWAVEOUT hwo = nullptr;
        if (waveOutOpen(&hwo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            return false;
        }

        WAVEHDR hdr{};
        std::vector<char> buf(count * 2);
        std::memcpy(buf.data(), samples, buf.size());
        hdr.lpData = buf.data();
        hdr.dwBufferLength = static_cast<DWORD>(buf.size());
        waveOutPrepareHeader(hwo, &hdr, sizeof(hdr));
        waveOutWrite(hwo, &hdr, sizeof(hdr));

        while (!(hdr.dwFlags & WHDR_DONE) && !g_playback_cancel.load() && !speech_cancel_flag().load()) {
            Sleep(5);
        }
        waveOutReset(hwo);
        waveOutUnprepareHeader(hwo, &hdr, sizeof(hdr));
        waveOutClose(hwo);
        return !speech_cancel_flag().load() && !g_playback_cancel.load();
    } catch (...) {
        return false;
    }
}

}  // namespace jarbis::voice::native
