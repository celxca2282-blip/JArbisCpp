#include "jarbis/core/command_splitter.hpp"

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

void test_split_compound() {
    const auto parts = jarbis::core::split_compound_commands("открой discord и закрой chrome");
    EXPECT_EQ(parts.size(), 2u);
    EXPECT_TRUE(parts[0].find("открой") != std::string::npos);
    EXPECT_TRUE(parts[1].find("закрой") != std::string::npos);
}

void test_split_single_verb() {
    const auto parts = jarbis::core::split_compound_commands("сверни spotify и telegram");
    EXPECT_EQ(parts.size(), 1u);
}

void test_merge_responses() {
    const auto merged = jarbis::core::merge_command_responses({"Открываю Discord, сэр.", "Закрываю Chrome, сэр."});
    EXPECT_TRUE(merged.find("Discord") != std::string::npos);
    EXPECT_TRUE(merged.find("Chrome") != std::string::npos);
}

struct Reg {
    Reg() {
        test_register("split_compound", test_split_compound);
        test_register("split_single_verb", test_split_single_verb);
        test_register("merge_responses", test_merge_responses);
    }
} reg;

}  // namespace
