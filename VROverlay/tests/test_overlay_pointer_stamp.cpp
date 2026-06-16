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
    failed += expect(!state.Get(0, vro::OverlayPointerSlot::Left, u, v), "cleared left stamp");
    failed += expect(!state.Get(0, vro::OverlayPointerSlot::Right, u, v), "cleared right stamp");
    failed += expect(!state.HasAny(0), "cleared overlay has no stamps");

    state.Set(1, vro::OverlayPointerSlot::Left, true, 0.25f, 0.75f);
    failed += expect(state.Get(1, vro::OverlayPointerSlot::Left, u, v), "left stamp valid");
    failed += expect(u == 0.25f, "left stamp u");
    failed += expect(v == 0.75f, "left stamp v");
    failed += expect(state.HasAny(1), "left stamp marks overlay active");
    failed += expect(!state.Get(1, vro::OverlayPointerSlot::Right, u, v), "right stamp still empty");

    state.Set(1, vro::OverlayPointerSlot::Right, true, 0.80f, 0.20f);
    failed += expect(state.Get(1, vro::OverlayPointerSlot::Right, u, v), "right stamp valid");
    failed += expect(u == 0.80f, "right stamp u");
    failed += expect(v == 0.20f, "right stamp v");

    state.Clear(1);
    failed += expect(!state.HasAny(1), "cleared overlay again");

    state.Set(vro::kMaxOverlayPointerStamps, vro::OverlayPointerSlot::Left, true, 0.5f, 0.5f);
    failed += expect(
        !state.Get(vro::kMaxOverlayPointerStamps, vro::OverlayPointerSlot::Left, u, v),
        "out of range set ignored");

    if (failed == 0) {
        std::printf("PASS: overlay_pointer_stamp\n");
    }
    return failed > 0 ? 1 : 0;
}