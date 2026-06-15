#include "jarbis/ai/response_parser.hpp"

#include <cstdio>

extern int g_test_failures;
#define EXPECT_TRUE(expr)                                                                          \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            std::fprintf(stderr, "  FAIL: %s (%s:%d)\n", #expr, __FILE__, __LINE__);               \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

#define EXPECT_EQ(a, b)                                                                            \
    do {                                                                                           \
        if ((a) != (b)) {                                                                          \
            std::fprintf(stderr, "  FAIL: %s != %s (%s:%d)\n", #a, #b, __FILE__, __LINE__);        \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

extern void test_register(const char* name, void (*fn)());

namespace {

void test_response_parser_close_minimize() {
    const auto r = jarbis::ai::parse_llm_response("Сверну.\nMINIMIZE_APP:discord\nCLOSE_APP:chrome");
    EXPECT_EQ(r.minimize_app_queries.size(), 1u);
    EXPECT_EQ(r.close_app_queries.size(), 1u);
    EXPECT_TRUE(r.minimize_app_queries[0] == "discord");
    EXPECT_TRUE(r.close_app_queries[0] == "chrome");
}

struct Reg {
    Reg() { test_register("response_parser_close_min", test_response_parser_close_minimize); }
} reg;

}  // namespace
