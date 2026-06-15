#include "jarbis/ai/search_module.hpp"

#include "jarbis/util/logger.hpp"

#include <windows.h>
#include <winhttp.h>

#include <nlohmann/json.hpp>

#include <sstream>
#include <vector>

namespace jarbis::ai {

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

std::string http_get(const std::wstring& host, const std::wstring& path) {
    HINTERNET session = WinHttpOpen(L"JArbisCpp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        return {};
    }
    HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        return {};
    }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return {};
    }
    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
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
        std::vector<char> buf(size);
        if (!WinHttpReadData(request, buf.data(), size, &downloaded)) {
            break;
        }
        response.append(buf.data(), downloaded);
    } while (size > 0);

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return response;
}

}  // namespace

std::string search_web(const std::string& query, int max_results) {
    JLOG_INFO("Ищу в сети: %s", query.c_str());
    try {
        std::wstring path = L"/?q=";
        for (wchar_t ch : utf8_to_wide(query)) {
            if (iswalnum(ch) || ch == L'-' || ch == L'_' || ch == L'.' || ch == L'~') {
                path += ch;
            } else if (ch == L' ') {
                path += L'+';
            } else {
                wchar_t hex[8];
                swprintf(hex, 8, L"%%%02X", static_cast<unsigned>(ch & 0xFF));
                path += hex;
            }
        }
        path += L"&format=json&no_html=1&skip_disambig=1";

        const std::string raw = http_get(L"api.duckduckgo.com", path);
        if (raw.empty()) {
            return "Ошибка доступа к сети.";
        }

        const auto j = nlohmann::json::parse(raw);
        std::ostringstream oss;
        int count = 0;

        if (j.contains("AbstractText") && j["AbstractText"].is_string()) {
            const auto abs = j["AbstractText"].get<std::string>();
            if (!abs.empty()) {
                oss << "- " << abs << "\n";
                ++count;
            }
        }

        if (j.contains("RelatedTopics") && j["RelatedTopics"].is_array()) {
            for (const auto& topic : j["RelatedTopics"]) {
                if (count >= max_results) {
                    break;
                }
                if (topic.contains("Text") && topic["Text"].is_string()) {
                    oss << "- " << topic["Text"].get<std::string>() << "\n";
                    ++count;
                }
            }
        }

        if (count == 0) {
            return "Ничего не найдено.";
        }
        return oss.str();
    } catch (const std::exception& e) {
        JLOG_ERROR("search_web: %s", e.what());
        return "Ошибка доступа к сети.";
    }
}

}  // namespace jarbis::ai
