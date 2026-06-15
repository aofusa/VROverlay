#include "OpenVRBridge/OverlayInputHandler.h"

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

int test_overlay_input() {
    int failed = 0;

    vro::ControllerPoseSample prev{.valid = true, .x = 1.0f, .y = 2.0f, .z = 3.0f};
    vro::ControllerPoseSample curr{.valid = true, .x = 1.5f, .y = 1.0f, .z = 3.5f};
    const auto delta = vro::ComputeDelta(prev, curr);
    failed += expect(delta.valid, "delta valid");
    failed += expect(delta.x == 0.5f, "delta x");
    failed += expect(delta.y == -1.0f, "delta y");

    vro::OverlayController controller;
    std::vector<vro::OverlayConfig> configs(1);
    configs[0].hand_attach = vro::HandAttachMode::RightPalm;
    controller.Configure(configs);

    vro::OverlayInputHandler input;
    input.HandleHudButton(vro::HudButton::CycleAttach, controller, 0);
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightDorsal,
        "hud cycle attach");

    if (failed == 0) {
        std::printf("PASS: overlay_input\n");
    }
    return failed > 0 ? 1 : 0;
}