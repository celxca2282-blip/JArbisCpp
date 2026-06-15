#include "jarbis/commands/browser_controller.hpp"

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

void test_site_alias_youtube() {
    const auto result = jarbis::commands::try_open_site_or_search("открой ютуб");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result->find("браузер") != std::string::npos || result->find("Открываю") != std::string::npos);
}

void test_search_marker() {
    const auto result = jarbis::commands::try_open_site_or_search("найди рецепт борща");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result->find("Ищу") != std::string::npos || result->find("ищу") != std::string::npos);
}

struct Reg {
    Reg() {
        test_register("browser_youtube", test_site_alias_youtube);
        test_register("browser_search", test_search_marker);
    }
} reg;

}  // namespace
