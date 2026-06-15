#include "jarbis/commands/confirmations.hpp"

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

void test_parse_confirmation() {
    const auto yes = jarbis::commands::parse_confirmation("да");
    EXPECT_TRUE(yes.has_value() && *yes);
    const auto no = jarbis::commands::parse_confirmation("нет");
    EXPECT_TRUE(no.has_value() && !*no);
    const auto unk = jarbis::commands::parse_confirmation("может быть");
    EXPECT_TRUE(!unk.has_value());
}

struct Reg {
    Reg() { test_register("confirmations", test_parse_confirmation); }
} reg;

}  // namespace
