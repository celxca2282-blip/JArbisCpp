#include "jarbis/config.hpp"
#include "jarbis/core/stt_text_utils.hpp"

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
#define EXPECT_CONTAINS(hay, needle)                                                               \
    do {                                                                                           \
        if ((hay).find(needle) == std::string::npos) {                                             \
            std::fprintf(stderr, "  FAIL: '%s' not in '%s' (%s:%d)\n", needle, (hay).c_str(),      \
                         __FILE__, __LINE__);                                                      \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

extern void test_register(const char* name, void (*fn)());

namespace {

void test_prompt_hallucination() {
    EXPECT_TRUE(jarbis::core::is_prompt_hallucination("настройки, калькулятор"));
    EXPECT_TRUE(!jarbis::core::is_prompt_hallucination("открой настройки"));
}

void test_normalize_stt_text() {
    const auto n1 = jarbis::core::normalize_stt_text("открой на стройке");
    EXPECT_CONTAINS(n1, "настройки");
    const auto n2 = jarbis::core::normalize_stt_text("открой на стройке вай fi");
    EXPECT_CONTAINS(n2, "wifi");
}

void test_launch_intent() {
    EXPECT_TRUE(jarbis::core::is_launch_intent("открой steam"));
    EXPECT_TRUE(!jarbis::core::is_launch_intent("какая погода"));
}

void test_confidence_margin() {
    auto& c = jarbis::config();
    c.stt_low_confidence_threshold = -0.82f;
    c.stt_low_confidence_margin = 0.06f;
    EXPECT_TRUE(jarbis::core::is_confidence_acceptable(-0.83f));
    EXPECT_TRUE(jarbis::core::is_confidence_acceptable(-0.848f));
    EXPECT_TRUE(!jarbis::core::is_confidence_acceptable(-0.89f));
}

struct Reg {
    Reg() {
        test_register("stt_prompt_hallucination", test_prompt_hallucination);
        test_register("stt_normalize", test_normalize_stt_text);
        test_register("stt_launch_intent", test_launch_intent);
        test_register("stt_confidence", test_confidence_margin);
    }
} reg;

}  // namespace
