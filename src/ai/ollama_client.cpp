#include "jarbis/ai/ollama_client.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>
#include <winhttp.h>

#include <nlohmann/json.hpp>

#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace jarbis::ai {

namespace {

struct ParsedUrl {
    std::wstring host;
    INTERNET_PORT port = 11434;
    bool https = false;
};

// Разбирает http://host:port для WinHTTP
ParsedUrl parse_base_url(const std::string& url) {
    ParsedUrl out;
    std::string rest = strutil::trim(url);
    if (rest.rfind("https://", 0) == 0) {
        out.https = true;
        rest = rest.substr(8);
    } else if (rest.rfind("http://", 0) == 0) {
        rest = rest.substr(7);
    }
    while (!rest.empty() && rest.back() == '/') {
        rest.pop_back();
    }
    const auto colon = rest.find(':');
    std::string host;
    if (colon != std::string::npos) {
        host = rest.substr(0, colon);
        try {
            out.port = static_cast<INTERNET_PORT>(std::stoi(rest.substr(colon + 1)));
        } catch (...) {
            out.port = out.https ? 443 : 80;
        }
    } else {
        host = rest;
        out.port = out.https ? 443 : 80;
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, nullptr, 0);
    out.host.assign(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, out.host.data(), len);
    return out;
}

std::string http_post_json(const ParsedUrl& url, const std::wstring& path, const std::string& body) {
    HINTERNET session = WinHttpOpen(L"JArbisCpp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        throw std::runtime_error("WinHttpOpen failed");
    }

    HINTERNET connect = WinHttpConnect(session, url.host.c_str(), url.port, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpConnect failed");
    }

    const DWORD flags = url.https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed");
    }

    const std::wstring ctype = L"Content-Type: application/json";
    WinHttpAddRequestHeaders(request, ctype.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);

    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            const_cast<char*>(body.data()), static_cast<DWORD>(body.size()),
                            static_cast<DWORD>(body.size()), 0)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpSendRequest failed");
    }

    if (!WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpReceiveResponse failed");
    }

    std::string response;
    DWORD size = 0;
    do {
        DWORD downloaded = 0;
        if (!WinHttpQueryDataAvailable(request, &size)) {
            break;
        }
        if (size == 0) {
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

bool ollama_is_available() {
    const auto& cfg = config();
    return !strutil::trim(cfg.ollama_model).empty() && !strutil::trim(cfg.ollama_base_url).empty();
}

std::string ollama_chat(const std::string& user_text, const std::string& system_prompt) {
    if (!ollama_is_available()) {
        return {};
    }

    try {
        const auto& cfg = config();
        std::string system = strutil::trim(system_prompt);
        if (system.empty()) {
            system = cfg.shard_hard_ollama_prompt;
        }

        nlohmann::json payload;
        payload["model"] = cfg.ollama_model;
        payload["stream"] = false;
        payload["messages"] = nlohmann::json::array({
            {{"role", "system"}, {"content", system}},
            {{"role", "user"}, {"content", user_text}},
        });

        const ParsedUrl url = parse_base_url(cfg.ollama_base_url);
        const std::string raw = http_post_json(url, L"/api/chat", payload.dump());
        const auto json = nlohmann::json::parse(raw);
        std::string text;
        if (json.contains("message") && json["message"].contains("content")) {
            text = json["message"]["content"].get<std::string>();
        }
        text = strutil::trim(text);
        if (!text.empty()) {
            JLOG_INFO("Ollama ответ (%zu символов)", text.size());
        }
        return text;
    } catch (const std::exception& e) {
        JLOG_WARN("Ollama: %s", e.what());
        return {};
    }
}

}  // namespace jarbis::ai
