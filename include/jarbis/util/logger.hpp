#pragma once

#include <memory>
#include <string>

namespace jarbis {

// Инициализация spdlog (консоль + файл)
void init_logging();

std::shared_ptr<void> logger();  // внутренний — используй макросы ниже

}  // namespace jarbis

#define JLOG_INFO(...)  ::jarbis::log_info(__VA_ARGS__)
#define JLOG_WARN(...)  ::jarbis::log_warn(__VA_ARGS__)
#define JLOG_ERROR(...) ::jarbis::log_error(__VA_ARGS__)

namespace jarbis {
void log_info(const char* fmt, ...);
void log_warn(const char* fmt, ...);
void log_error(const char* fmt, ...);
}  // namespace jarbis
