// Простой раннер тестов без внешних фреймворков
#include <cstdio>
#include <cstdlib>

int g_test_failures = 0;

void test_register(const char* name, void (*fn)());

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
            ++g_test_failures;                                                                       \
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

namespace {

struct TestCase {
    const char* name;
    void (*fn)();
    TestCase* next;
};

TestCase* g_head = nullptr;

}  // namespace

void test_register(const char* name, void (*fn)()) {
    auto* node = new TestCase{name, fn, g_head};
    g_head = node;
}

#define REGISTER_TEST(fn)                                                                          \
    namespace {                                                                                    \
    struct Reg_##fn {                                                                              \
        Reg_##fn() { test_register(#fn, fn); }                                                     \
    } reg_##fn;                                                                                    \
    }

int main() {
    int total = 0;
    for (auto* p = g_head; p; p = p->next) {
        ++total;
    }

    std::printf("JArbis C++ tests (%d)\n", total);
    for (auto* p = g_head; p; p = p->next) {
        std::printf("  %s\n", p->name);
        p->fn();
    }

    if (g_test_failures == 0) {
        std::printf("OK: все тесты пройдены.\n");
        return EXIT_SUCCESS;
    }
    std::printf("FAIL: ошибок %d\n", g_test_failures);
    return EXIT_FAILURE;
}
