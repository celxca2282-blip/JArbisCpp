#include "jarbis/voice/voice_bridge.hpp"
#include "jarbis/voice/voice_preset_utils.hpp"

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

extern void test_register(const char* name, void (*fn)());

namespace {

jarbis::voice::VoicePreset make_preset(const char* engine, bool offline) {
    jarbis::voice::VoicePreset p;
    p.engine = engine;
    p.offline = offline;
    return p;
}

void test_preset_needs_python() {
    EXPECT_TRUE(jarbis::voice::preset_needs_python(make_preset("edge", false)));
    EXPECT_TRUE(!jarbis::voice::preset_needs_python(make_preset("piper", true)));
    EXPECT_TRUE(!jarbis::voice::preset_needs_python(make_preset("sapi", true)));
    EXPECT_TRUE(jarbis::voice::preset_needs_python(make_preset("custom", false)));
    EXPECT_TRUE(!jarbis::voice::preset_needs_python(make_preset("custom", true)));
}

struct Reg {
    Reg() {
        test_register("voice_preset_python", test_preset_needs_python);
    }
} reg;

}  // namespace
