#include "jarbis/util/string_utils.hpp"

#include <cstdio>
#include <string>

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
            std::fprintf(stderr, "  FAIL: '%s' != '%s' (%s:%d)\n", (a).c_str(), (b).c_str(),     \
                         __FILE__, __LINE__);                                                      \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

extern void test_register(const char* name, void (*fn)());

namespace {

void test_normalize_text() {
    EXPECT_EQ(jarbis::strutil::normalize_text("  Open Steam!  "), std::string("open steam"));
    EXPECT_EQ(jarbis::strutil::normalize_text("Ёлка"), std::string("Елка"));
}

void test_has_open_verb() {
    EXPECT_TRUE(jarbis::strutil::has_open_verb("открой браузер"));
    EXPECT_TRUE(jarbis::strutil::has_open_verb("Launch game"));
    EXPECT_TRUE(!jarbis::strutil::has_open_verb("какая погода"));
}

void test_split_words() {
    const auto words = jarbis::strutil::split_words("один два три");
    EXPECT_TRUE(words.size() == 3);
    EXPECT_EQ(words[1], std::string("два"));
}

struct Reg {
    Reg() {
        test_register("str_normalize", test_normalize_text);
        test_register("str_open_verb", test_has_open_verb);
        test_register("str_split_words", test_split_words);
    }
} reg;

}  // namespace
