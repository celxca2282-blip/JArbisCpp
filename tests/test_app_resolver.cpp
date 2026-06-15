#include "jarbis/commands/app_scanner.hpp"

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

void test_normalize_app_query() {
    const auto q = jarbis::commands::normalize_app_query("открой Steam");
    EXPECT_TRUE(q.find("steam") != std::string::npos);
    const auto disc = jarbis::commands::normalize_app_query("запусти дискорд");
    EXPECT_TRUE(disc.find("дискорд") != std::string::npos || disc.find("discord") != std::string::npos);
}

void test_find_app_discord() {
    const auto discord = jarbis::commands::find_app("discord");
    EXPECT_TRUE(discord.entry.has_value() || discord.ambiguous);
}

void test_matches_known_alias() {
    EXPECT_TRUE(jarbis::commands::matches_known_app_alias("spotify"));
    EXPECT_TRUE(jarbis::commands::matches_known_app_alias("discord"));
}

void test_extract_tokens() {
    const auto tokens = jarbis::commands::extract_app_tokens("открой discord", "открой discord");
    EXPECT_TRUE(!tokens.empty());
}

struct Reg {
    Reg() {
        test_register("app_normalize", test_normalize_app_query);
        test_register("app_find_discord", test_find_app_discord);
        test_register("app_known_alias", test_matches_known_alias);
        test_register("app_extract_tokens", test_extract_tokens);
    }
} reg;

}  // namespace
