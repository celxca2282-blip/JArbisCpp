#include "jarbis/commands/command_registry.hpp"

#include <cstdio>

extern int g_test_failures;
#define EXPECT_TRUE(expr)                                                                          \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            std::fprintf(stderr, "  FAIL: %s (%s:%d)\n", #expr, __FILE__, __LINE__);               \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

extern void test_register(const char* name, void (*fn)());

namespace {

void test_settings_response() {
    EXPECT_TRUE(jarbis::commands::settings_response("open_settings_wifi").find("Wi") !=
                std::string::npos);
    EXPECT_TRUE(jarbis::commands::settings_response("open_calculator").find("калькулятор") !=
                std::string::npos);
}

void test_is_control_action() {
    EXPECT_TRUE(jarbis::commands::settings_target("open_settings_wifi") == "network-wifi");
    EXPECT_TRUE(jarbis::commands::settings_target("open_settings") == "");
}

void test_llm_section_hints() {
    const auto section = jarbis::commands::build_llm_commands_section();
    EXPECT_TRUE(section.find("OPEN_APP") != std::string::npos);
    EXPECT_TRUE(section.find("open_settings_bluetooth") != std::string::npos);
    EXPECT_TRUE(section.find("CLOSE_APP") != std::string::npos);
    EXPECT_TRUE(section.find("MINIMIZE_APP") != std::string::npos);
}

struct Reg {
    Reg() {
        test_register("settings_response", test_settings_response);
        test_register("settings_target", test_is_control_action);
        test_register("llm_section_hints", test_llm_section_hints);
    }
} reg;

}  // namespace
