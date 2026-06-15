#include "jarbis/core/performance_profiles.hpp"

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
            std::fprintf(stderr, "  FAIL: %s != %s (%s:%d)\n", #a, #b, __FILE__, __LINE__);        \
            ++g_test_failures;                                                                     \
        }                                                                                          \
    } while (0)

extern void test_register(const char* name, void (*fn)());

namespace {

void test_normalize_performance_mode() {
    using jarbis::core::MODE_FAST;
    using jarbis::core::MODE_HARD;
    using jarbis::core::MODE_QUALITY;
    using jarbis::core::normalize_performance_mode;
    EXPECT_EQ(normalize_performance_mode("fast"), MODE_FAST);
    EXPECT_EQ(normalize_performance_mode("quality"), MODE_QUALITY);
    EXPECT_EQ(normalize_performance_mode("hard"), MODE_HARD);
    EXPECT_EQ(normalize_performance_mode("хард"), MODE_HARD);
}

void test_mode_badge() {
    const auto [badge, color] = jarbis::core::get_mode_badge(jarbis::core::MODE_FAST);
    EXPECT_TRUE(badge.find("FAST") != std::string::npos);
    EXPECT_TRUE(!color.empty());
}

void test_stt_overrides_hard() {
    const auto overrides = jarbis::core::stt_env_overrides(jarbis::core::MODE_HARD, "medium");
    bool has_retry = false;
    for (const auto& [key, val] : overrides) {
        if (key == "STT_RETRY_ON_LOW_CONFIDENCE" && val == "1") {
            has_retry = true;
        }
    }
    EXPECT_TRUE(has_retry);
}

struct Reg {
    Reg() {
        test_register("perf_normalize", test_normalize_performance_mode);
        test_register("perf_badge", test_mode_badge);
        test_register("perf_stt_overrides", test_stt_overrides_hard);
    }
} reg;

}  // namespace
