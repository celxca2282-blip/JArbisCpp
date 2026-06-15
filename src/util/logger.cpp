#include "jarbis/util/logger.hpp"

#include "jarbis/config.hpp"

#include <cstdarg>
#include <memory>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace jarbis {

namespace {
std::shared_ptr<spdlog::logger> g_log;
}

void init_logging() {
    if (g_log) {
        return;
    }
    try {
        ensure_data_dirs();
        auto console = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        auto file = std::make_shared<spdlog::sinks::basic_file_sink_mt>(
            config().log_file.string(), true);
        std::vector<spdlog::sink_ptr> sinks{console, file};
        g_log = std::make_shared<spdlog::logger>("jarbis", sinks.begin(), sinks.end());
        g_log->set_pattern("[%Y-%m-%d %H:%M:%S] [%^%l%$] %v");
        g_log->set_level(spdlog::level::info);
        spdlog::register_logger(g_log);
    } catch (const std::exception& e) {
        spdlog::warn("Лог в файл недоступен: {}", e.what());
        if (!g_log) {
            g_log = spdlog::stdout_color_mt("jarbis");
        }
    }
}

static void log_v(spdlog::level::level_enum level, const char* fmt, va_list args) {
    if (!g_log) {
        init_logging();
    }
    char buf[4096];
    vsnprintf(buf, sizeof(buf), fmt, args);
    g_log->log(level, "{}", buf);
}

void log_info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log_v(spdlog::level::info, fmt, args);
    va_end(args);
}

void log_warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log_v(spdlog::level::warn, fmt, args);
    va_end(args);
}

void log_error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log_v(spdlog::level::err, fmt, args);
    va_end(args);
}

}  // namespace jarbis
