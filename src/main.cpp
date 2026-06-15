// main.cpp — точка входа JArbis C++
#include "jarbis/commands/game_scanner.hpp"
#include "jarbis/config.hpp"
#include "jarbis/core/assistant_engine.hpp"
#include "jarbis/core/core_server.hpp"
#include "jarbis/gui/gui_app.hpp"
#include "jarbis/util/logger.hpp"

#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

#ifdef _WIN32
void setup_console_utf8() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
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

std::vector<std::string> get_utf8_args() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> result;
    if (!argv) {
        return result;
    }
    result.reserve(static_cast<size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        result.push_back(wide_to_utf8(argv[i]));
    }
    LocalFree(argv);
    return result;
}
#endif

int run_cli(const std::vector<std::string>& args) {
    jarbis::ensure_data_dirs();
    jarbis::init_logging();
    JLOG_INFO("JArbis C++ CLI v%s", jarbis::config().version.c_str());

    bool voice = false;
    bool text = false;
    bool scan_games = false;
    std::string once_text;

    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--voice" || arg == "-v") {
            voice = true;
        } else if (arg == "--text" || arg == "-t") {
            text = true;
        } else if (arg == "--scan-games") {
            scan_games = true;
        } else if (arg == "--once" && i + 1 < args.size()) {
            once_text = args[++i];
        } else if (arg == "--core-server") {
            int port = 17847;
            if (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) {
                port = std::stoi(args[++i]);
            }
            return jarbis::core::run_core_server(port);
        } else if (arg == "--win32-gui") {
            return jarbis::gui::run_gui();
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "jarbis --core-server [port] — движок для Python GUI (порт 17847)\n"
                      << "jarbis --win32-gui       — старый Win32 HUD (не рекомендуется)\n"
                      << "jarbis --cli             — консольный голосовой режим\n"
                      << "jarbis --text            — текстовый CLI\n"
                      << "jarbis --once \"…\"       — одна фраза\n"
                      << "jarbis --scan-games      — скан игр\n"
                      << "\nПо умолчанию запускайте Python HUD: C:\\JArbis\\launch_hybrid.bat\n";
            return 0;
        }
    }

    if (scan_games) {
        const auto games = jarbis::commands::scan_games();
        std::cout << "Найдено игр: " << games.size() << "\n";
        for (const auto& g : games) {
            std::cout << "- " << g.display_name << " [" << g.source << "] " << g.exe_path << "\n";
        }
        return 0;
    }

    jarbis::core::AssistantEngine engine;

    if (!once_text.empty()) {
        const std::string reply = engine.process_text(once_text);
        std::cout << "JArbis: " << reply << "\n";
        return 0;
    }

    if (voice) {
        engine.run_voice_loop();
    } else if (text) {
        engine.run_text_loop();
    } else {
        engine.run_voice_loop();
    }
    return 0;
}

bool wants_cli(const std::vector<std::string>& args) {
    for (size_t i = 1; i < args.size(); ++i) {
        const auto& a = args[i];
        if (a == "--cli" || a == "--text" || a == "-t" || a == "--voice" || a == "-v" ||
            a == "--once" || a == "--scan-games" || a == "--help" || a == "-h" ||
            a == "--core-server" || a == "--win32-gui") {
            return true;
        }
    }
    return false;
}

}  // namespace

#ifdef _WIN32
int wmain(int, wchar_t**) {
    setup_console_utf8();
    const auto args = get_utf8_args();
    if (wants_cli(args)) {
        return run_cli(args);
    }
    std::cout << "JArbis C++ v" << jarbis::config().version << "\n"
              << "Win32 HUD отключён по умолчанию — используйте Python HUD:\n"
              << "  C:\\JArbis\\launch_hybrid.bat\n"
              << "Или: jarbis --core-server | jarbis --win32-gui\n";
    return 1;
}
#else
int main(int argc, char* argv[]) {
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    if (wants_cli(args)) {
        return run_cli(args);
    }
    return jarbis::gui::run_gui();
}
#endif
