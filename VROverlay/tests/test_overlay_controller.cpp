#include "OpenVRBridge/OverlayController.h"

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

int test_overlay_controller() {
    int failed = 0;
    std::vector<vro::OverlayConfig> configs(1);
    configs[0].name = L"MainDesktop";
    configs[0].opacity = 0.8f;
    configs[0].hand_attach = vro::HandAttachMode::RightPalm;
    configs[0].visible = true;

    vro::OverlayController controller;
    controller.Configure(configs);

    failed += expect(controller.Count() == 1, "controller count");
    failed += expect(controller.State(0).opacity == 0.8f, "initial opacity");

    controller.ToggleVisible(0);
    failed += expect(!controller.State(0).visible, "toggle visible");

    controller.AdjustOpacity(0, 0.1f);
    failed += expect(controller.State(0).opacity > 0.89f, "opacity up");

    controller.BeginGrab(0);
    controller.ApplyGrabDelta(0, 0.1f, 0.2f, -0.3f);
    failed += expect(controller.State(0).grab_active, "grab active");
    failed += expect(controller.State(0).attach_offset_x > 0.09f, "grab delta x");

    controller.EndGrab(0);
    failed += expect(!controller.State(0).grab_active, "grab ended");

    vro::OverlayConfig synced{};
    controller.SyncToConfig(0, synced);
    failed += expect(synced.visible == controller.State(0).visible, "sync visible");
    failed += expect(synced.hand_attach == controller.State(0).attach, "sync attach");

    if (failed == 0) {
        std::printf("PASS: overlay_controller\n");
    }
    return failed > 0 ? 1 : 0;
}