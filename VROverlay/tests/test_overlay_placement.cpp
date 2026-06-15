#include "OpenVRBridge/OverlayPlacement.h"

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

int test_overlay_placement() {
    int failed = 0;
    float x = 1.0f;
    float y = 2.0f;
    float z = 3.0f;

    vro::AccumulateOffset(x, y, z, vro::PlacementDelta{.x = 0.5f, .y = -1.0f, .z = 0.25f});
    failed += expect(x == 1.5f, "accumulate x");
    failed += expect(y == 1.0f, "accumulate y");
    failed += expect(z == 3.25f, "accumulate z");

    vro::SetWorldPosition(x, y, z, -1.0f, 1.2f, -2.0f);
    failed += expect(x == -1.0f && y == 1.2f && z == -2.0f, "set world position");

    if (failed == 0) {
        std::printf("PASS: overlay_placement\n");
    }
    return failed > 0 ? 1 : 0;
}