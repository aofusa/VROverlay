#include "Config/OverlayAttach.h"
#include "OpenVRBridge/HandAttachTransform.h"
#include "OpenVRBridge/OverlayController.h"
#include "OpenVRBridge/OverlayInputHandler.h"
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
    failed += expect(
        controller.State(0).has_custom_attach_transform,
        "hand grab stores custom attach transform");
    failed += expect(!controller.State(0).has_world_rotation, "hand grab clears world rotation");

    const auto& device_to_overlay = controller.State(0).attach_transform;
    const auto recomposed = vro::Multiply34(controller_pose, device_to_overlay);
    failed += expect(Near(recomposed.m[0][3], controller.State(0).world_x), "hand grab offset x");
    failed += expect(Near(recomposed.m[1][3], controller.State(0).world_y), "hand grab offset y");
    failed += expect(Near(recomposed.m[2][3], controller.State(0).world_z), "hand grab offset z");

    auto rotated_overlay = vro::IdentityTransform();
    rotated_overlay.m[0][0] = 0.0f;
    rotated_overlay.m[0][2] = 1.0f;
    rotated_overlay.m[2][0] = -1.0f;
    rotated_overlay.m[2][2] = 0.0f;
    controller_pose = vro::IdentityTransform();
    controller.BeginGrab(0, 1, controller_pose, rotated_overlay);
    controller.EndGrab(0, release);
    const auto rotated_recomposed = vro::Multiply34(controller_pose, controller.State(0).attach_transform);
    failed += expect(Near(rotated_recomposed.m[0][0], rotated_overlay.m[0][0]), "hand grab rotation 00");
    failed += expect(Near(rotated_recomposed.m[0][2], rotated_overlay.m[0][2]), "hand grab rotation 02");
    failed += expect(Near(rotated_recomposed.m[2][0], rotated_overlay.m[2][0]), "hand grab rotation 20");

    controller.CycleAttachMode(0);
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightDorsal,
        "cycle from right palm to right dorsal");

    auto& world_state = controller.MutableState(0);
    world_state.attach = vro::HandAttachMode::WorldFixed;
    vro::OverlayController::ApplyAttachPlacementDefaults(world_state);
    failed += expect(world_state.align_world_to_hmd_pending, "world attach pending hmd facing");
    failed += expect(!world_state.has_world_rotation, "world attach waits for hmd pose");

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

    failed += expect(
        vro::OverlayInputHandler::GripEngaged(0.05f, false),
        "grip light press threshold");
    failed += expect(
        !vro::OverlayInputHandler::GripEngaged(0.02f, false),
        "grip below press threshold");
    failed += expect(
        vro::OverlayInputHandler::GripEngaged(0.03f, true),
        "grip hysteresis hold");
    failed += expect(
        !vro::OverlayInputHandler::GripEngaged(0.01f, true),
        "grip release threshold");

    controller.MutableState(0).attach = vro::HandAttachMode::RightPalm;
    controller.MutableState(0).grab_active = true;
    controller.MutableState(0).world_transform = vro::IdentityTransform();
    controller.NudgeGrabDepth(0, 0.05f);
    failed += expect(controller.State(0).world_z > 0.04f, "grab depth nudge");

    auto resize_pose = vro::IdentityTransform();
    controller.MutableState(0).grab_active = false;
    const float width_idle = controller.State(0).width_meters;
    controller.UpdateGrabResize(0, resize_pose, true);
    failed += expect(
        controller.State(0).width_meters == width_idle,
        "grab resize ignored when not grabbing");

    controller.MutableState(0).grab_active = true;
    const float width_before = controller.State(0).width_meters;
    controller.UpdateGrabResize(0, resize_pose, true);
    vro::TranslateAlongLocalAxis(resize_pose, 2, 0.1f);
    controller.UpdateGrabResize(0, resize_pose, true);
    failed += expect(controller.State(0).width_meters > width_before, "grab resize grows");

    controller.MutableState(0).grab_active = true;
    controller.MutableState(0).width_meters = width_before;
    auto frozen_overlay = vro::TranslationTransform(0.0f, 1.0f, -2.0f);
    auto frozen_controller = vro::IdentityTransform();
    controller.BeginGrab(0, 1, frozen_controller, frozen_overlay);
    controller.UpdateGrabTransform(0, frozen_controller);
    const float frozen_z = controller.State(0).world_z;

    controller.UpdateGrabResize(0, frozen_controller, true);
    vro::TranslateAlongLocalAxis(frozen_controller, 2, 0.25f);
    controller.UpdateGrabResize(0, frozen_controller, true);
    failed += expect(
        Near(controller.State(0).world_z, frozen_z),
        "resize keeps overlay position");

    vro::TranslateAlongLocalAxis(frozen_controller, 0, 0.4f);
    controller.UpdateGrabResize(0, frozen_controller, true);
    failed += expect(
        Near(controller.State(0).world_z, frozen_z),
        "resize ignores lateral hand motion");

    controller.UpdateGrabResize(0, frozen_controller, false);
    controller.UpdateGrabTransform(0, frozen_controller);
    failed += expect(
        Near(controller.State(0).world_z, frozen_z),
        "resize end resync avoids jump");

    controller.MutableState(0).grab_active = false;
    controller.MutableState(0).attach = vro::HandAttachMode::RightPalm;
    controller.MutableState(0).has_custom_attach_transform = true;
    controller.MutableState(0).attach_offset_x = 0.12f;
    controller.MutableState(0).width_meters = 0.42f;
    failed += expect(controller.ResetOverlayPlacement(0), "reset placement");
    failed += expect(
        !controller.State(0).has_custom_attach_transform,
        "reset clears custom attach");
    failed += expect(
        controller.State(0).attach_offset_x == 0.0f,
        "reset clears attach offsets");
    failed += expect(
        controller.State(0).width_meters == vro::WidthForAttachMode(vro::HandAttachMode::RightPalm),
        "reset restores default width");

    vro::OverlayConfig reset_synced{};
    controller.SyncToConfig(0, reset_synced);
    failed += expect(
        reset_synced.width_meters == vro::WidthForAttachMode(vro::HandAttachMode::RightPalm),
        "sync restores default width");
    failed += expect(
        !reset_synced.has_custom_attach_transform,
        "sync clears custom attach flag");

    if (failed == 0) {
        std::printf("PASS: overlay_controller\n");
    }
    return failed > 0 ? 1 : 0;
}