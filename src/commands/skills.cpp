#include "jarbis/commands/skills.hpp"

#include "jarbis/util/logger.hpp"

#include <windows.h>
#include <winhttp.h>

#include <chrono>
#include <ctime>
#include <regex>
#include <sstream>

namespace jarbis::commands {

namespace {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

std::string http_get_wttr() {
    HINTERNET session = WinHttpOpen(L"JArbisCpp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        return {};
    }
    HINTERNET connect = WinHttpConnect(session, L"wttr.in", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        return {};
    }
    HINTERNET request =
        WinHttpOpenRequest(connect, L"GET", L"/?lang=ru&format=%C,+%t", nullptr, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return {};
    }
    const wchar_t* headers = L"User-Agent: curl/7.64.1\r\n";
    if (!WinHttpSendRequest(request, headers, static_cast<DWORD>(-1), nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return {};
    }
    std::string response;
    DWORD size = 0;
    do {
        DWORD downloaded = 0;
        if (!WinHttpQueryDataAvailable(request, &size) || size == 0) {
            break;
        }
        std::string buf(size, '\0');
        if (!WinHttpReadData(request, buf.data(), size, &downloaded)) {
            break;
        }
        buf.resize(downloaded);
        response += buf;
    } while (size > 0);
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return response;
}

std::string format_weather_for_speech(std::string text) {
    text = std::regex_replace(text, std::regex(R"(\+)"), "плюс ");
    text = std::regex_replace(text, std::regex(R"(-)"), "минус ");
    text = std::regex_replace(text, std::regex(R"(°C)"), " градусов");
    text = std::regex_replace(text, std::regex(R"((?<=\d)\s*C\b)"), " градусов");
    text = std::regex_replace(text, std::regex(R"(\s+)"), " ");
    return text;
}

}  // namespace

std::string get_time() {
    try {
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_s(&tm, &t);
        std::ostringstream oss;
        oss << "Сейчас " << tm.tm_hour << " часов " << tm.tm_min << " минут";
        return oss.str();
    } catch (...) {
        return "Не удалось получить текущее время.";
    }
}

std::string get_weather() {
    try {
        const std::string raw = http_get_wttr();
        if (raw.empty()) {
            return "Не удалось получить погоду, сэр.";
        }
        return "Погода: " + format_weather_for_speech(raw) + ", сэр.";
    } catch (const std::exception& e) {
        JLOG_ERROR("get_weather: %s", e.what());
        return "Не удалось получить погоду, сэр.";
    }
}

}  // namespace jarbis::commands
