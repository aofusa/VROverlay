#include "UI/OverlayPointerDraw.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_overlay_pointer_draw() {
    int failed = 0;
    std::vector<uint8_t> pixels(64 * 64 * 4, 0);
    const uint32_t pitch = 64 * 4;

    vro::DrawPointerOnBGRA(pixels.data(), 64, 64, pitch, 0.5f, 0.5f);

    const uint32_t center = 32 * pitch + 32 * 4;
    failed += expect(pixels[center + 3] > 0, "pointer center alpha");
    failed += expect(pixels[center + 2] > 200, "pointer center red");

    std::fill(pixels.begin(), pixels.end(), uint8_t{0});
    vro::DrawPointerOnBGRA(pixels.data(), 64, 64, pitch, 0.5f, 0.5f, 0, 165, 255);
    failed += expect(pixels[center + 1] > 100, "left pointer green channel");

    const uint32_t row = 32 * pitch;
    failed += expect(pixels[row + 3] > 0, "horizontal guide alpha");

    if (failed == 0) {
        std::printf("PASS: overlay_pointer_draw\n");
    }
    return failed > 0 ? 1 : 0;
}