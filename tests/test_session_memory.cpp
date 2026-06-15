#include "jarbis/core/session_memory.hpp"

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

void test_session_memory_answer() {
    jarbis::core::clear_session_memory();
    jarbis::core::record_session_exchange("открой discord", "Открываю Discord, сэр.");
    const auto answer = jarbis::core::try_session_answer("что ты открывал");
    EXPECT_TRUE(answer.has_value());
    EXPECT_TRUE(answer->find("discord") != std::string::npos || answer->find("Discord") != std::string::npos);
}

void test_session_question_detect() {
    EXPECT_TRUE(jarbis::core::looks_like_session_question("что ты делал"));
    EXPECT_TRUE(!jarbis::core::looks_like_session_question("открой discord"));
}

struct Reg {
    Reg() {
        test_register("session_answer", test_session_memory_answer);
        test_register("session_question", test_session_question_detect);
    }
} reg;

}  // namespace
