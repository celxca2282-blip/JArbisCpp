#include "jarbis/ai/llm_client.hpp"

#include "jarbis/ai/personality_profiles.hpp"
#include "jarbis/ai/memory_module.hpp"
#include "jarbis/commands/command_registry.hpp"
#include "jarbis/core/session_memory.hpp"
#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <windows.h>
#include <winhttp.h>

#include <nlohmann/json.hpp>
#include <stdexcept>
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

std::string wide_to_utf8(const std::wstring& ws) {
    if (ws.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, out.data(), len, nullptr, nullptr);
    return out;
}

std::string http_post_json(const std::wstring& host, const std::wstring& path, const std::string& body,
                           const std::wstring& api_key) {
    HINTERNET session = WinHttpOpen(L"JArbisCpp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        throw std::runtime_error("WinHttpOpen failed");
    }

    HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpConnect failed");
    }

    HINTERNET request = WinHttpOpenRequest(connect, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed");
    }

    const std::wstring auth = L"Authorization: Bearer " + api_key;
    const std::wstring ctype = L"Content-Type: application/json";
    const std::wstring referer = L"HTTP-Referer: https://github.com/celxca2282-blip/JArbis";
    const std::wstring title = L"X-Title: JArbisCpp";
    WinHttpAddRequestHeaders(request, auth.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
    WinHttpAddRequestHeaders(request, ctype.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
    WinHttpAddRequestHeaders(request, referer.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
    WinHttpAddRequestHeaders(request, title.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);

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

std::string friendly_llm_error() {
    if (!has_api_key()) {
        return "ИИ недоступен: не задан OPENAI_API_KEY в .env, сэр. Локальные команды работают.";
    }
    return "ИИ сейчас недоступен, сэр. Проверьте интернет или ключ OpenRouter.";
}

std::string LlmClient::build_system_prompt() const {
    std::ostringstream oss;
    oss << "Ты — Джарвис, ИИ-ассистент на Windows.\n"
        << "Правила:\n"
        << "1. Поиск: [SEARCH:запрос]\n"
        << "2. Команда: [EXEC:имя]\n"
        << "3. Программа: [OPEN_APP:имя латиницей]\n"
        << "4. Память: [SAVE_MEMORY:ключ=значение]\n"
        << "5. Ответы — 1-2 коротких предложения для озвучки, без эмодзи.\n"
        << get_llm_personality_addon() << "\n"
        << get_memory_string() << "\n";
    const auto session_ctx = core::get_session_context_for_llm();
    if (!session_ctx.empty()) {
        oss << session_ctx << "\n";
    }
    oss << commands::build_llm_commands_section();
    return oss.str();
}

void LlmClient::clear_history() {
    history_.clear();
}

std::string LlmClient::chat(const std::vector<ChatMessage>& messages) {
    if (!has_api_key()) {
        return friendly_llm_error();
    }

    nlohmann::json payload;
    payload["model"] = config().model_name;
    nlohmann::json msgs = nlohmann::json::array();

    msgs.push_back({{"role", "system"}, {"content", build_system_prompt()}});
    for (const auto& m : history_) {
        msgs.push_back({{"role", m.role}, {"content", m.content}});
    }
    for (const auto& m : messages) {
        msgs.push_back({{"role", m.role}, {"content", m.content}});
    }
    payload["messages"] = msgs;

    const std::string body = payload.dump();
    const auto& cfg = config();

    try {
        const std::wstring host = L"openrouter.ai";
        const std::wstring path = L"/api/v1/chat/completions";
        const std::string raw = http_post_json(host, path, body, utf8_to_wide(cfg.api_key));
        if (strutil::trim(raw).empty()) {
            JLOG_ERROR("OpenRouter: пустой ответ");
            return friendly_llm_error();
        }
        const auto json = nlohmann::json::parse(raw);
        if (json.contains("error")) {
            JLOG_ERROR("OpenRouter error: %s", json["error"].dump().c_str());
            return friendly_llm_error();
        }
        const std::string content = json["choices"][0]["message"]["content"].get<std::string>();
        for (const auto& m : messages) {
            if (m.role == "user") {
                history_.push_back(m);
            }
        }
        history_.push_back({"assistant", content});
        JLOG_INFO("Ответ OpenRouter (%zu символов)", content.size());
        return content;
    } catch (const std::exception& e) {
        JLOG_ERROR("LLM: %s", e.what());
        return friendly_llm_error();
    }
}

}  // namespace jarbis::ai
