#include "OpenVRBridge/HandAttachTransform.h"
#include "OpenVRBridge/OverlayController.h"
#include "OpenVRBridge/TransformMath.h"

#include <cmath>
#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

bool Near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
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

    const auto overlay_world = vro::TranslationTransform(0.0f, 1.2f, -1.5f);
    auto controller_pose = vro::IdentityTransform();
    controller.BeginGrab(0, 1, controller_pose, overlay_world);
    failed += expect(controller.State(0).grab_active, "grab active");
    failed += expect(controller.State(0).grab_device == 1, "grab device");

    vro::SetTranslation(controller_pose, 0.1f, 0.2f, -0.3f);
    controller.UpdateGrabTransform(0, controller_pose);
    failed += expect(controller.State(0).world_x > 0.09f, "grab delta x");
    failed += expect(controller.State(0).world_y > 1.39f, "grab delta y");
    failed += expect(controller.State(0).world_z < -1.79f, "grab delta z");
    failed += expect(controller.State(0).has_world_rotation, "grab rotation flag");

    vro::GrabReleaseContext release{};
    release.attach_controller_world = &controller_pose;
    controller.EndGrab(0, release);
    failed += expect(!controller.State(0).grab_active, "grab ended");
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightPalm,
        "grab keeps attach mode");
    failed += expect(!controller.State(0).has_world_rotation, "hand grab clears world rotation");

    const auto base = vro::HandAttachBaseTransform(vro::HandAttachMode::RightPalm);
    auto device_to_overlay = base;
    device_to_overlay.m[0][3] += controller.State(0).attach_offset_x;
    device_to_overlay.m[1][3] += controller.State(0).attach_offset_y;
    device_to_overlay.m[2][3] += controller.State(0).attach_offset_z;
    const auto recomposed = vro::Multiply34(controller_pose, device_to_overlay);
    failed += expect(Near(recomposed.m[0][3], controller.State(0).world_x), "hand grab offset x");
    failed += expect(Near(recomposed.m[1][3], controller.State(0).world_y), "hand grab offset y");
    failed += expect(Near(recomposed.m[2][3], controller.State(0).world_z), "hand grab offset z");

    controller.CycleAttachMode(0);
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightDorsal,
        "cycle from right palm to right dorsal");

    controller.MutableState(0).attach = vro::HandAttachMode::RightPalm;
    vro::OverlayController::ApplyAttachPlacementDefaults(controller.MutableState(0));
    controller.CycleAttachMode(0);
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightDorsal,
        "cycle attach mode");
    failed += expect(controller.State(0).attach_offset_z == 0.0f, "hand attach z reset");

    controller.CycleAttachMode(0);
    controller.CycleAttachMode(0);
    controller.CycleAttachMode(0);
    controller.CycleAttachMode(0);
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::None,
        "cycle to head attach");
    failed += expect(controller.State(0).attach_offset_y == 1.5f, "head attach y preset");

    vro::OverlayConfig synced{};
    controller.SyncToConfig(0, synced);
    failed += expect(synced.visible == controller.State(0).visible, "sync visible");
    failed += expect(synced.hand_attach == controller.State(0).attach, "sync attach");
    failed += expect(synced.width_meters == 1.5f, "sync head width");

    std::vector<vro::OverlayConfig> legacy(1);
    legacy[0].hand_attach = vro::HandAttachMode::RightPalm;
    legacy[0].pos_z = -1.5f;
    vro::OverlayController legacy_controller;
    legacy_controller.Configure(legacy);
    failed += expect(
        legacy_controller.State(0).attach_offset_z == 0.0f,
        "legacy hand attach z normalized");

    if (failed == 0) {
        std::printf("PASS: overlay_controller\n");
    }
    return failed > 0 ? 1 : 0;
}