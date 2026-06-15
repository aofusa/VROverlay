#include "GPU/WristHudFont.h"

#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_wrist_hud_font() {
    int failed = 0;

    const uint8_t* a = vro::wristfont::PatternForLetter(L'A');
    const uint8_t* z = vro::wristfont::PatternForLetter(L'z');
    failed += expect(a != nullptr && z != nullptr, "letter patterns");
    failed += expect(a != z, "distinct letter patterns");
    failed += expect(vro::wristfont::PatternForLetter(L'!') == nullptr, "unsupported glyph");

    if (failed == 0) {
        std::printf("PASS: wrist_hud_font\n");
    }
    return failed > 0 ? 1 : 0;
}