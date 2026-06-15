#include "jarbis/commands/window_manager.hpp"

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

void test_all_windows_query() {
    EXPECT_TRUE(jarbis::commands::is_all_windows_query("восстанови все окна"));
    EXPECT_TRUE(!jarbis::commands::is_all_windows_query("открой discord"));
}

void test_resize_no_mouse_conflict() {
    const auto r = jarbis::commands::try_resize_window("прокрути вниз");
    EXPECT_TRUE(!r.has_value());
}

struct Reg {
    Reg() {
        test_register("window_all_query", test_all_windows_query);
        test_register("window_resize_guard", test_resize_no_mouse_conflict);
    }
} reg;

}  // namespace
