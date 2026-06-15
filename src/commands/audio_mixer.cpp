#include "jarbis/commands/audio_mixer.hpp"

#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <psapi.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "psapi.lib")

namespace jarbis::commands {

namespace {

// Голосовые синонимы -> ключ процесса
const std::map<std::string, std::string> kVoiceAliases = {
    {"discord", "discord"}, {"дискорд", "discord"}, {"дисcord", "discord"},
    {"chrome", "chrome"}, {"хром", "chrome"},
    {"edge", "edge"}, {"эдж", "edge"},
    {"firefox", "firefox"},
    {"steam", "steam"}, {"стим", "steam"},
    {"spotify", "spotify"}, {"спотифай", "spotify"},
    {"telegram", "telegram"}, {"телеграм", "telegram"},
    {"opera", "opera"},
    {"obs", "obs"},
    {"valorant", "valorant"}, {"валорант", "valorant"},
    {"cs2", "cs2"},
    {"minecraft", "minecraft"}, {"майнкрафт", "minecraft"},
    {"игра", "game"}, {"игру", "game"}, {"игры", "game"},
};

const std::map<std::string, std::vector<std::string>> kProcessAliases = {
    {"discord", {"discord.exe"}},
    {"chrome", {"chrome.exe"}},
    {"edge", {"msedge.exe"}},
    {"firefox", {"firefox.exe"}},
    {"steam", {"steam.exe", "steamwebhelper.exe"}},
    {"spotify", {"spotify.exe"}},
    {"telegram", {"telegram.exe"}},
    {"opera", {"opera.exe"}},
    {"obs", {"obs64.exe", "obs32.exe"}},
    {"valorant", {"valorant.exe", "valorant-win64-shipping.exe"}},
    {"cs2", {"cs2.exe"}},
    {"minecraft", {"minecraft.exe"}},
};

const std::map<std::string, std::vector<std::string>> kDeviceHints = {
    {"headphones", {"headphone", "headset", "гарнитур", "наушник", "airpods", "buds"}},
    {"speakers", {"speaker", "speakers", "realtek", "колонк", "динамик", "display", "monitor",
                  "nvidia", "hdmi"}},
};

const std::vector<std::string> kNonGameProcesses = {
    "chrome.exe", "msedge.exe", "firefox.exe", "discord.exe", "spotify.exe", "telegram.exe",
    "explorer.exe", "searchhost.exe", "systemsettings.exe", "applicationframehost.exe",
    "audiodg.exe", "svchost.exe",
};

const std::vector<std::string> kGameHints = {
    "game", "shipping", "unity", "unreal", "cs2", "valorant", "dota", "minecraft",
    "steamwebhelper", "r5apex", "fortnite", "gta",
};

// IPolicyConfig для переключения устройства вывода (недокументированный COM)
MIDL_INTERFACE("f867965f-42fa-4707-b416-cddcb8724cb2")
IPolicyConfig : public IUnknown {
public:
    virtual HRESULT STDMETHODCALLTYPE unused1() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused2() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused3() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused4() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused5() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused6() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused7() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused8() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused9() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused10() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR deviceId, int role) = 0;
};

const CLSID kClsidPolicyConfig = {
    0x870af99c, 0x1714, 0x48cf, {0x81, 0x20, 0x6a, 0x33, 0x69, 0x66, 0xbe, 0x56}};

struct AudioSessionInfo {
    std::string process_name;
    std::string display_name;
    int volume_percent = 0;
    bool muted = false;
};

void ensure_com() {
    static bool initialized = false;
    if (!initialized) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        initialized = true;
    }
}

std::string to_lower_ascii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), len, nullptr, nullptr);
    return out;
}

std::string process_name_from_pid(DWORD pid) {
    if (pid == 0) {
        return {};
    }
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!proc) {
        return {};
    }
    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    std::string result;
    if (QueryFullProcessImageNameW(proc, 0, path, &size)) {
        const std::wstring wpath(path);
        const auto pos = wpath.find_last_of(L"\\/");
        const std::wstring name = (pos == std::wstring::npos) ? wpath : wpath.substr(pos + 1);
        result = to_lower_ascii(wide_to_utf8(name));
    }
    CloseHandle(proc);
    return result;
}

bool process_matches_alias(const std::string& process_name, const std::string& alias_key) {
    const auto proc = to_lower_ascii(process_name);
    if (proc.empty()) {
        return false;
    }
    if (alias_key == "game") {
        if (std::find(kNonGameProcesses.begin(), kNonGameProcesses.end(), proc) !=
            kNonGameProcesses.end()) {
            return false;
        }
        for (const auto& hint : kGameHints) {
            if (proc.find(hint) != std::string::npos) {
                return true;
            }
        }
        return proc.size() > 4 && proc.find(".exe") != std::string::npos &&
               proc != "dllhost.exe" && proc != "runtimebroker.exe";
    }
    const auto it = kProcessAliases.find(alias_key);
    if (it == kProcessAliases.end()) {
        return false;
    }
    for (const auto& pattern : it->second) {
        if (proc == pattern || proc.find(pattern) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::vector<AudioSessionInfo> list_sessions() {
    std::vector<AudioSessionInfo> result;
    try {
        ensure_com();
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    IID_PPV_ARGS(&enumerator)))) {
            return result;
        }

        IMMDevice* device = nullptr;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
            enumerator->Release();
            return result;
        }

        IAudioSessionManager2* session_mgr = nullptr;
        if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&session_mgr)))) {
            device->Release();
            enumerator->Release();
            return result;
        }

        IAudioSessionEnumerator* session_enum = nullptr;
        if (FAILED(session_mgr->GetSessionEnumerator(&session_enum))) {
            session_mgr->Release();
            device->Release();
            enumerator->Release();
            return result;
        }

        int count = 0;
        session_enum->GetCount(&count);
        for (int i = 0; i < count; ++i) {
            IAudioSessionControl* control = nullptr;
            if (FAILED(session_enum->GetSession(i, &control))) {
                continue;
            }
            IAudioSessionControl2* control2 = nullptr;
            if (FAILED(control->QueryInterface(IID_PPV_ARGS(&control2)))) {
                control->Release();
                continue;
            }
            DWORD pid = 0;
            control2->GetProcessId(&pid);
            const std::string proc = process_name_from_pid(pid);
            if (proc.empty()) {
                control2->Release();
                control->Release();
                continue;
            }
            ISimpleAudioVolume* volume = nullptr;
            if (FAILED(control->QueryInterface(IID_PPV_ARGS(&volume)))) {
                control2->Release();
                control->Release();
                continue;
            }
            float level = 0.0f;
            BOOL muted = FALSE;
            volume->GetMasterVolume(&level);
            volume->GetMute(&muted);
            AudioSessionInfo info;
            info.process_name = proc;
            info.display_name = proc;
            info.volume_percent = static_cast<int>(level * 100.0f + 0.5f);
            info.muted = muted == TRUE;
            result.push_back(std::move(info));
            volume->Release();
            control2->Release();
            control->Release();
        }

        session_enum->Release();
        session_mgr->Release();
        device->Release();
        enumerator->Release();
    } catch (const std::exception& e) {
        JLOG_ERROR("list_sessions: %s", e.what());
    }
    return result;
}

std::string normalize_app_alias(const std::string& raw) {
    auto key = strutil::replace_yo(strutil::to_lower(raw));
    key = strutil::trim(key);
    if (key.empty()) {
        return {};
    }
    const auto it = kVoiceAliases.find(key);
    if (it != kVoiceAliases.end()) {
        return it->second;
    }
    if (kProcessAliases.count(key) || key == "game") {
        return key;
    }
    const auto latin = std::regex_replace(key, std::regex(R"([^a-z0-9_\-])"), "");
    if (kProcessAliases.count(latin) || latin == "game") {
        return latin;
    }
    const auto vit = kVoiceAliases.find(latin);
    if (vit != kVoiceAliases.end()) {
        return vit->second;
    }
    for (const auto& [voice, canonical] : kVoiceAliases) {
        if (voice.find(key) != std::string::npos || key.find(voice) != std::string::npos) {
            return canonical;
        }
    }
    return {};
}

bool set_sessions_volume(const std::string& alias_key, int percent, std::set<std::string>& names) {
    ensure_com();
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return false;
    }
    IMMDevice* device = nullptr;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        enumerator->Release();
        return false;
    }
    IAudioSessionManager2* session_mgr = nullptr;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(&session_mgr)))) {
        device->Release();
        enumerator->Release();
        return false;
    }
    IAudioSessionEnumerator* session_enum = nullptr;
    if (FAILED(session_mgr->GetSessionEnumerator(&session_enum))) {
        session_mgr->Release();
        device->Release();
        enumerator->Release();
        return false;
    }

    const float level = static_cast<float>(percent) / 100.0f;
    int count = 0;
    session_enum->GetCount(&count);
    int updated = 0;
    for (int i = 0; i < count; ++i) {
        IAudioSessionControl* control = nullptr;
        if (FAILED(session_enum->GetSession(i, &control))) {
            continue;
        }
        IAudioSessionControl2* control2 = nullptr;
        if (FAILED(control->QueryInterface(IID_PPV_ARGS(&control2)))) {
            control->Release();
            continue;
        }
        DWORD pid = 0;
        control2->GetProcessId(&pid);
        const std::string proc = process_name_from_pid(pid);
        if (!process_matches_alias(proc, alias_key)) {
            control2->Release();
            control->Release();
            continue;
        }
        ISimpleAudioVolume* volume = nullptr;
        if (SUCCEEDED(control->QueryInterface(IID_PPV_ARGS(&volume)))) {
            volume->SetMute(FALSE, nullptr);
            volume->SetMasterVolume(level, nullptr);
            names.insert(proc);
            ++updated;
            volume->Release();
        }
        control2->Release();
        control->Release();
    }

    session_enum->Release();
    session_mgr->Release();
    device->Release();
    enumerator->Release();
    return updated > 0;
}

bool mute_sessions(const std::string& alias_key, bool mute, std::set<std::string>& names) {
    ensure_com();
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return false;
    }
    IMMDevice* device = nullptr;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        enumerator->Release();
        return false;
    }
    IAudioSessionManager2* session_mgr = nullptr;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(&session_mgr)))) {
        device->Release();
        enumerator->Release();
        return false;
    }
    IAudioSessionEnumerator* session_enum = nullptr;
    if (FAILED(session_mgr->GetSessionEnumerator(&session_enum))) {
        session_mgr->Release();
        device->Release();
        enumerator->Release();
        return false;
    }

    const BOOL flag = mute ? TRUE : FALSE;
    int count = 0;
    session_enum->GetCount(&count);
    int updated = 0;
    for (int i = 0; i < count; ++i) {
        IAudioSessionControl* control = nullptr;
        if (FAILED(session_enum->GetSession(i, &control))) {
            continue;
        }
        IAudioSessionControl2* control2 = nullptr;
        if (FAILED(control->QueryInterface(IID_PPV_ARGS(&control2)))) {
            control->Release();
            continue;
        }
        DWORD pid = 0;
        control2->GetProcessId(&pid);
        const std::string proc = process_name_from_pid(pid);
        if (!process_matches_alias(proc, alias_key)) {
            control2->Release();
            control->Release();
            continue;
        }
        ISimpleAudioVolume* volume = nullptr;
        if (SUCCEEDED(control->QueryInterface(IID_PPV_ARGS(&volume)))) {
            volume->SetMute(flag, nullptr);
            names.insert(proc);
            ++updated;
            volume->Release();
        }
        control2->Release();
        control->Release();
    }

    session_enum->Release();
    session_mgr->Release();
    device->Release();
    enumerator->Release();
    return updated > 0;
}

std::string describe_active_sessions(int limit = 5) {
    const auto sessions = list_sessions();
    if (sessions.empty()) {
        return "Сейчас нет активных аудиопотоков, сэр.";
    }
    std::ostringstream oss;
    oss << "Слышу: ";
    const int n = std::min(limit, static_cast<int>(sessions.size()));
    for (int i = 0; i < n; ++i) {
        if (i > 0) {
            oss << "; ";
        }
        const auto& s = sessions[static_cast<size_t>(i)];
        oss << s.display_name << " — " << (s.muted ? "без звука" : std::to_string(s.volume_percent) + " процентов");
    }
    if (static_cast<int>(sessions.size()) > limit) {
        oss << " и ещё " << (sessions.size() - static_cast<size_t>(limit)) << ".";
    }
    oss << ", сэр.";
    return oss.str();
}

std::string switch_output_device(const std::string& device_kind) {
    const auto it = kDeviceHints.find(device_kind);
    if (it == kDeviceHints.end()) {
        return "Неизвестный тип устройства, сэр.";
    }
    try {
        ensure_com();
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    IID_PPV_ARGS(&enumerator)))) {
            return "Переключение устройств недоступно, сэр.";
        }
        IMMDeviceCollection* collection = nullptr;
        if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection))) {
            enumerator->Release();
            return "Не удалось перечислить устройства, сэр.";
        }

        IPolicyConfig* policy = nullptr;
        if (FAILED(CoCreateInstance(kClsidPolicyConfig, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy)))) {
            collection->Release();
            enumerator->Release();
            return "Переключение устройств недоступно, сэр.";
        }

        UINT count = 0;
        collection->GetCount(&count);
        std::string chosen_name;
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* dev = nullptr;
            if (FAILED(collection->Item(i, &dev))) {
                continue;
            }
            IPropertyStore* props = nullptr;
            if (FAILED(dev->OpenPropertyStore(STGM_READ, &props))) {
                dev->Release();
                continue;
            }
            PROPVARIANT var{};
            PropVariantInit(&var);
            std::wstring friendly_wide;
            if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &var))) {
                if (var.vt == VT_LPWSTR && var.pwszVal) {
                    friendly_wide = var.pwszVal;
                }
                PropVariantClear(&var);
            }
            props->Release();

            const std::string friendly = to_lower_ascii(wide_to_utf8(friendly_wide));
            bool match = false;
            for (const auto& hint : it->second) {
                if (friendly.find(hint) != std::string::npos) {
                    match = true;
                    break;
                }
            }
            if (!match) {
                dev->Release();
                continue;
            }

            LPWSTR device_id = nullptr;
            if (SUCCEEDED(dev->GetId(&device_id))) {
                policy->SetDefaultEndpoint(device_id, 0);  // eConsole
                policy->SetDefaultEndpoint(device_id, 1);  // eMultimedia
                chosen_name = wide_to_utf8(friendly_wide);
                CoTaskMemFree(device_id);
            }
            dev->Release();
            if (!chosen_name.empty()) {
                break;
            }
        }

        policy->Release();
        collection->Release();
        enumerator->Release();

        if (chosen_name.empty()) {
            const std::string label = (device_kind == "headphones") ? "наушники" : "колонки";
            return "Не нашёл " + label + " среди активных устройств, сэр.";
        }
        return "Переключил звук на " + chosen_name + ", сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("switch_output_device: %s", e.what());
        return "Не удалось переключить устройство вывода, сэр.";
    }
}

std::string detect_app_alias(const std::string& cleaned) {
    std::vector<std::pair<std::string, std::string>> sorted(kVoiceAliases.begin(), kVoiceAliases.end());
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    for (const auto& [voice, canonical] : sorted) {
        if (std::regex_search(cleaned, std::regex("\\b" + voice + "\\b"))) {
            return canonical;
        }
    }
    for (const auto& [app_key, _] : kProcessAliases) {
        if (std::regex_search(cleaned, std::regex("\\b" + app_key + "\\b"))) {
            return app_key;
        }
    }
    return {};
}

std::optional<int> detect_percent(const std::string& cleaned) {
    std::smatch m;
    if (!std::regex_search(cleaned, m, std::regex(R"((\d{1,3})\s*(?:%|процент|percent)?)"))) {
        return std::nullopt;
    }
    const int value = std::stoi(m[1].str());
    if (value >= 0 && value <= 100) {
        return value;
    }
    return std::nullopt;
}

}  // namespace

std::optional<std::string> parse_local_audio_command(const std::string& text) {
    auto cleaned = strutil::replace_yo(strutil::to_lower(text));
    for (char& ch : cleaned) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 128 && !std::isalnum(c) && !std::isspace(c) && ch != '%') {
            ch = ' ';
        }
    }
    cleaned = std::regex_replace(cleaned, std::regex(R"(\s+)"), " ");
    cleaned = strutil::trim(cleaned);
    if (cleaned.empty()) {
        return std::nullopt;
    }

    if (std::regex_search(cleaned, std::regex(R"(\b(какие|что|кто)\b.*\b(звук|игра|громк)\b)")) ||
        std::regex_search(cleaned, std::regex(R"(\b(список|перечисли).*(приложен|звук|громк))"))) {
        return std::string("list_audio_sessions");
    }

    if (std::regex_search(cleaned, std::regex(R"(переключ.*звук|звук.*на\s+(наушник|колонк|динамик|speaker|headphone))"))) {
        for (const auto& h : kDeviceHints.at("headphones")) {
            if (cleaned.find(h) != std::string::npos) {
                return std::string("audio_device_headphones");
            }
        }
        for (const auto& h : kDeviceHints.at("speakers")) {
            if (cleaned.find(h) != std::string::npos) {
                return std::string("audio_device_speakers");
            }
        }
    }

    const auto app_alias = detect_app_alias(cleaned);
    if (app_alias.empty()) {
        return std::nullopt;
    }

    if (std::regex_search(cleaned, std::regex(R"(\b(заглуш\w*|выключ\w*|mute|без звука)\b)"))) {
        return std::string("app_mute_") + app_alias;
    }
    if (std::regex_search(cleaned, std::regex(R"(\b(включи звук|со звуком|unmute)\b)"))) {
        return std::string("app_unmute_") + app_alias;
    }

    const auto percent = detect_percent(cleaned);
    if (percent && std::regex_search(
                       cleaned,
                       std::regex(R"(\b(громк\w*|приглуш\w*|потише|громче|volume|звук|сделай|постав\w*|установ\w*)\b)"))) {
        return std::string("app_volume_") + app_alias + "_" + std::to_string(*percent);
    }
    if (std::regex_search(cleaned, std::regex(R"(\b(приглуш\w*|потише|громче)\b)"))) {
        return std::string("app_volume_") + app_alias + "_30";
    }
    return std::nullopt;
}

std::string execute_audio_command(const std::string& command_id) {
    try {
        if (command_id == "list_audio_sessions") {
            return describe_active_sessions();
        }
        if (command_id.rfind("audio_device_", 0) == 0) {
            return switch_output_device(command_id.substr(13));
        }
        if (command_id.rfind("app_mute_", 0) == 0) {
            const auto alias = normalize_app_alias(command_id.substr(9));
            if (alias.empty()) {
                return "Не знаю приложение, сэр.";
            }
            std::set<std::string> names;
            if (!mute_sessions(alias, true, names)) {
                return "Не вижу активный звук от «" + alias + "», сэр. Запустите приложение и повторите.";
            }
            std::string label = alias;
            if (!names.empty()) {
                label = *names.begin();
            }
            return "Заглушил " + label + ", сэр.";
        }
        if (command_id.rfind("app_unmute_", 0) == 0) {
            const auto alias = normalize_app_alias(command_id.substr(11));
            if (alias.empty()) {
                return "Не знаю приложение, сэр.";
            }
            std::set<std::string> names;
            if (!mute_sessions(alias, false, names)) {
                return "Не вижу активный звук от «" + alias + "», сэр.";
            }
            std::string label = alias;
            if (!names.empty()) {
                label = *names.begin();
            }
            return "Включил звук " + label + ", сэр.";
        }
        if (command_id.rfind("app_volume_", 0) == 0) {
            const auto tail = command_id.substr(11);
            std::smatch m;
            if (!std::regex_match(tail, m, std::regex(R"(^([a-z0-9_]+)_(\d{1,3})$)"))) {
                return "Не удалось разобрать команду громкости, сэр.";
            }
            const auto alias = normalize_app_alias(m[1].str());
            if (alias.empty()) {
                return "Не знаю приложение, сэр.";
            }
            const int percent = std::stoi(m[2].str());
            std::set<std::string> names;
            if (!set_sessions_volume(alias, percent, names)) {
                return "Не вижу активный звук от «" + alias + "», сэр. Запустите приложение и повторите.";
            }
            std::string label = alias;
            if (!names.empty()) {
                label = *names.begin();
            }
            return "Громкость " + label + " — " + std::to_string(percent) + " процентов, сэр.";
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("execute_audio_command: %s", e.what());
    }
    return "Не удалось выполнить аудиокоманду, сэр.";
}

bool set_master_mute(bool mute) {
    try {
        ensure_com();
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    IID_PPV_ARGS(&enumerator)))) {
            return false;
        }
        IMMDevice* device = nullptr;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
            enumerator->Release();
            return false;
        }
        IAudioEndpointVolume* volume = nullptr;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&volume)))) {
            device->Release();
            enumerator->Release();
            return false;
        }
        const BOOL flag = mute ? TRUE : FALSE;
        const HRESULT hr = volume->SetMute(flag, nullptr);
        volume->Release();
        device->Release();
        enumerator->Release();
        return SUCCEEDED(hr);
    } catch (...) {
        return false;
    }
}

std::vector<OutputDevice> list_output_devices() {
    std::vector<OutputDevice> out;
    try {
        ensure_com();
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    IID_PPV_ARGS(&enumerator)))) {
            return out;
        }
        IMMDeviceCollection* collection = nullptr;
        if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection))) {
            enumerator->Release();
            return out;
        }
        UINT count = 0;
        collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* dev = nullptr;
            if (FAILED(collection->Item(i, &dev))) {
                continue;
            }
            LPWSTR device_id = nullptr;
            std::wstring friendly_wide;
            IPropertyStore* props = nullptr;
            if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props))) {
                PROPVARIANT var{};
                PropVariantInit(&var);
                if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &var))) {
                    if (var.vt == VT_LPWSTR && var.pwszVal) {
                        friendly_wide = var.pwszVal;
                    }
                    PropVariantClear(&var);
                }
                props->Release();
            }
            if (SUCCEEDED(dev->GetId(&device_id)) && device_id) {
                OutputDevice item;
                item.id = wide_to_utf8(device_id);
                item.label = friendly_wide.empty() ? item.id : wide_to_utf8(friendly_wide);
                out.push_back(std::move(item));
                CoTaskMemFree(device_id);
            }
            dev->Release();
        }
        collection->Release();
        enumerator->Release();
    } catch (const std::exception& e) {
        JLOG_ERROR("list_output_devices: %s", e.what());
    }
    return out;
}

bool set_default_output_device(const std::string& device_id) {
    if (device_id.empty()) {
        return false;
    }
    try {
        ensure_com();
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    IID_PPV_ARGS(&enumerator)))) {
            return false;
        }
        IPolicyConfig* policy = nullptr;
        if (FAILED(CoCreateInstance(kClsidPolicyConfig, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy)))) {
            enumerator->Release();
            return false;
        }
        const std::wstring wide_id(device_id.begin(), device_id.end());
        policy->SetDefaultEndpoint(wide_id.c_str(), 0);
        policy->SetDefaultEndpoint(wide_id.c_str(), 1);
        policy->Release();
        enumerator->Release();
        JLOG_INFO("Переключено устройство вывода: %s", device_id.c_str());
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("set_default_output_device: %s", e.what());
        return false;
    }
}

}  // namespace jarbis::commands
