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

void test_response_parser_brackets() {
    const auto r = jarbis::ai::parse_llm_response("Привет [EXEC:get_time] сэр.");
    EXPECT_EQ(r.exec_commands.size(), 1u);
    EXPECT_TRUE(r.exec_commands[0] == "get_time");
    EXPECT_TRUE(r.clean_text.find("Привет") != std::string::npos);
}

void test_response_parser_bare_tags() {
    const auto r = jarbis::ai::parse_llm_response("Открываю.\nEXEC:open_browser\nOPEN_APP:discord");
    EXPECT_EQ(r.exec_commands.size(), 1u);
    EXPECT_EQ(r.open_app_queries.size(), 1u);
    EXPECT_TRUE(r.exec_commands[0] == "open_browser");
    EXPECT_TRUE(r.open_app_queries[0] == "discord");
}

void test_response_parser_memory() {
    const auto r = jarbis::ai::parse_llm_response("SAVE_MEMORY:name=Иван");
    EXPECT_EQ(r.memories_to_save.size(), 1u);
    EXPECT_TRUE(r.memories_to_save[0].first == "name");
}

struct Reg {
    Reg() {
        test_register("response_parser_brackets", test_response_parser_brackets);
        test_register("response_parser_bare", test_response_parser_bare_tags);
        test_register("response_parser_memory", test_response_parser_memory);
    }
} reg;

}  // namespace
