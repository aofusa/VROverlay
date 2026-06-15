#include "Config/OverlayAttach.h"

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

int test_overlay_attach() {
    int failed = 0;
    vro::HandAttachMode mode{};

    failed += expect(vro::ParseHandAttach(L"right-palm", mode), "parse right-palm");
    failed += expect(mode == vro::HandAttachMode::RightPalm, "right-palm enum");

    failed += expect(vro::ParseHandAttach(L"left_palm", mode), "parse left_palm");
    failed += expect(mode == vro::HandAttachMode::LeftPalm, "left_palm enum");

    failed += expect(vro::ParseHandAttach(L"world_fixed", mode), "parse world");
    failed += expect(mode == vro::HandAttachMode::WorldFixed, "world enum");

    failed += expect(vro::ParseHandAttach(L"head", mode), "parse head");
    failed += expect(mode == vro::HandAttachMode::None, "head enum");

    failed += expect(
        vro::HandAttachUsesRightController(vro::HandAttachMode::RightPalm),
        "right palm uses right");
    failed += expect(
        vro::HandAttachUsesLeftController(vro::HandAttachMode::LeftPalm),
        "left palm uses left");
    failed += expect(
        vro::HandAttachIsWorldFixed(vro::HandAttachMode::WorldFixed),
        "world fixed flag");
    failed += expect(
        vro::HandAttachIsHeadAnchored(vro::HandAttachMode::None),
        "head anchored flag");

    mode = vro::HandAttachMode::RightPalm;
    for (int i = 0; i < 6; ++i) {
        mode = vro::CycleHandAttachMode(mode);
    }
    failed += expect(mode == vro::HandAttachMode::RightPalm, "attach cycle wraps");

    failed += expect(
        vro::WidthForAttachMode(vro::HandAttachMode::RightPalm) == 0.20f,
        "hand attach width");
    failed += expect(
        vro::WidthForAttachMode(vro::HandAttachMode::None) == 1.5f,
        "head attach width");

    if (failed == 0) {
        std::printf("PASS: overlay_attach\n");
    }
    return failed > 0 ? 1 : 0;
}