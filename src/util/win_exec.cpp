#include "jarbis/util/win_exec.hpp"

#include "jarbis/util/logger.hpp"

#include <windows.h>
#include <shellapi.h>

#include <string>

namespace jarbis::win {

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

bool run_hidden(const std::wstring& cmd) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmd;
    if (!CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

}  // namespace

bool shell_open(const std::wstring& target) {
    try {
        const HINSTANCE r =
            ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<intptr_t>(r) > 32;
    } catch (...) {
        return false;
    }
}

bool open_url(const std::string& url) {
    return shell_open(utf8_to_wide(url));
}

bool open_settings(const std::string& settings_id) {
    std::string uri = "ms-settings:";
    if (!settings_id.empty() && settings_id != "settings") {
        uri += settings_id;
    }
    return shell_open(utf8_to_wide(uri));
}

bool open_explorer() {
    return shell_open(L"explorer.exe");
}

bool open_notepad() {
    return shell_open(L"notepad.exe");
}

bool open_calculator() {
    return shell_open(L"calc.exe");
}

bool open_cmd() {
    return shell_open(L"cmd.exe");
}

bool open_task_manager() {
    return shell_open(L"taskmgr.exe");
}

bool open_browser() {
    return open_url("https://google.com");
}

bool open_paint() {
    return shell_open(L"mspaint.exe");
}

bool set_master_volume_percent(int percent) {
    if (percent < 0) {
        percent = 0;
    }
    if (percent > 100) {
        percent = 100;
    }
    std::wstring ps =
        L"powershell.exe -NoProfile -Command \"$obj = New-Object -ComObject WScript.Shell; "
        L"1..50 | ForEach-Object { $obj.SendKeys([char]174) }; 1.." +
        std::to_wstring(percent / 2) + L" | ForEach-Object { $obj.SendKeys([char]175) }\"";
    const bool ok = run_hidden(ps);
    if (!ok) {
        JLOG_WARN("Не удалось установить громкость через PowerShell");
    }
    return ok;
}

}  // namespace jarbis::win
