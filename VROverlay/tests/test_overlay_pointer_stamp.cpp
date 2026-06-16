#include "UI/OverlayPointerStamp.h"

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

int test_overlay_pointer_stamp() {
    int failed = 0;
    auto& state = vro::GlobalOverlayPointerStampState();

    state.Clear(0);
    float u = 0.0f;
    float v = 0.0f;
    failed += expect(!state.Get(0, u, v), "cleared stamp is invalid");

    state.Set(1, true, 0.25f, 0.75f);
    failed += expect(state.Get(1, u, v), "set stamp is valid");
    failed += expect(u == 0.25f, "stamp u");
    failed += expect(v == 0.75f, "stamp v");

    state.Clear(1);
    failed += expect(!state.Get(1, u, v), "cleared stamp again");

    state.Set(vro::kMaxOverlayPointerStamps, true, 0.5f, 0.5f);
    failed += expect(!state.Get(vro::kMaxOverlayPointerStamps, u, v), "out of range set ignored");

    if (failed == 0) {
        std::printf("PASS: overlay_pointer_stamp\n");
    }
    return failed > 0 ? 1 : 0;
}