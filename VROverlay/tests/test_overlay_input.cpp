#include "OpenVRBridge/OverlayInputHandler.h"
#include "UI/WristHudLayout.h"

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

    vro::ClockState clock{.time_hhmm = L"12:00"};
    vro::BatterySnapshot battery{};
    const auto model = vro::BuildWristHudModel(
        clock,
        battery,
        controller,
        L"MainDesktop",
        0,
        vro::WristHudDisplayMode::Full,
        false,
        true);

    vro::WristHudDisplayMode display_mode = vro::WristHudDisplayMode::Full;
    failed += expect(
        vro::ApplyHudParameterAtU(
            vro::HudParameter::Attach,
            0.25f,
            model,
            controller,
            0,
            display_mode,
            display_mode),
        "attach slider apply");
    failed += expect(
        controller.State(0).attach == vro::HandAttachMode::RightDorsal,
        "attach slider mode");

    failed += expect(
        vro::OverlayInputHandler::DesktopGrabBeginEligible(true, 0.05f, false, 0.0f),
        "grab begin with light grip");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabBeginEligible(true, 0.04f, false, 0.0f),
        "grab begin blocked below light grip");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabBeginEligible(true, 0.50f, true, 0.50f),
        "grab begin blocked while trigger held");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabBeginEligible(true, 0.50f, false, 0.20f),
        "grab begin blocked while trigger axis deflected");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabBeginEligible(false, 0.50f, false, 0.0f),
        "grab begin requires grip edge");
    failed += expect(
        vro::OverlayInputHandler::DesktopInteractionAllows(
            1, vr::k_unTrackedDeviceIndexInvalid, false),
        "interaction allowed with no owner");
    failed += expect(
        vro::OverlayInputHandler::DesktopInteractionAllows(1, 1, false),
        "interaction allowed for owner device");
    failed += expect(
        !vro::OverlayInputHandler::DesktopInteractionAllows(1, 2, false),
        "interaction blocked for non-owner device");
    failed += expect(
        vro::OverlayInputHandler::DesktopInteractionAllows(1, 2, true),
        "interaction allowed during passive mouse follow");

    const std::array<int32_t, vr::k_unControllerStateAxisCount> knuckles_axes{
        vr::k_eControllerAxis_Joystick,
        vr::k_eControllerAxis_Trigger,
        vr::k_eControllerAxis_Trigger,
        vr::k_eControllerAxis_None,
        vr::k_eControllerAxis_None};
    failed += expect(
        vro::OverlayInputHandler::JoystickAxisIndexFromTypes(knuckles_axes) == 0,
        "knuckles joystick axis index");
    failed += expect(
        vro::OverlayInputHandler::TriggerAxisIndexFromTypes(knuckles_axes) == 1,
        "knuckles trigger axis index");

    const std::array<int32_t, vr::k_unControllerStateAxisCount> vive_axes{
        vr::k_eControllerAxis_TrackPad,
        vr::k_eControllerAxis_Trigger,
        vr::k_eControllerAxis_None,
        vr::k_eControllerAxis_None,
        vr::k_eControllerAxis_None};

    const std::array<int32_t, vr::k_unControllerStateAxisCount> knuckles_runtime_axes{
        vr::k_eControllerAxis_TrackPad,
        vr::k_eControllerAxis_Trigger,
        vr::k_eControllerAxis_Trigger,
        vr::k_eControllerAxis_None,
        vr::k_eControllerAxis_None};
    failed += expect(
        vro::OverlayInputHandler::ResolveJoystickAxisIndex(knuckles_runtime_axes, "knuckles") == 0,
        "knuckles runtime thumbstick axis");
    failed += expect(
        vro::OverlayInputHandler::ResolveJoystickAxisIndex(vive_axes, "vive_controller") < 0,
        "vive runtime has no thumbstick axis");

    vr::VRControllerState_t analog_state{};
    analog_state.rAxis[0].y = 0.75f;
    failed += expect(
        !vro::OverlayInputHandler::IsDigitalStickInput(analog_state, true),
        "analog stick deflection allowed");

    vr::VRControllerState_t touchpad_click_state{};
    touchpad_click_state.ulButtonPressed =
        vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Touchpad);
    touchpad_click_state.rAxis[0].y = 1.0f;
    failed += expect(
        vro::OverlayInputHandler::IsDigitalStickInput(touchpad_click_state, true),
        "trackpad click blocked on index thumbstick slot");
    failed += expect(
        vro::OverlayInputHandler::ReadJoystickAxisY(touchpad_click_state, 0, true) == 1.0f,
        "full stick deflection kept with trackpad click");

    vr::VRControllerState_t joystick_click_state{};
    joystick_click_state.ulButtonPressed =
        vr::ButtonMaskFromId(vr::k_EButton_IndexController_JoyStick);
    joystick_click_state.rAxis[0].y = -1.0f;
    failed += expect(
        vro::OverlayInputHandler::ReadJoystickAxisY(joystick_click_state, 0, false) == -1.0f,
        "full stick deflection kept with joystick click");

    vr::VRControllerState_t touchpad_tap_state{};
    touchpad_tap_state.ulButtonPressed =
        vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Touchpad);
    touchpad_tap_state.rAxis[0].y = 0.02f;
    failed += expect(
        vro::OverlayInputHandler::ReadJoystickAxisY(touchpad_tap_state, 0, true) == 0.0f,
        "trackpad tap without analog deflection blocked");

    failed += expect(
        vro::OverlayInputHandler::DesktopGrabResizeArmed(true, 0.50f, 0.0f),
        "resize armed with firm grip");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabResizeArmed(true, 0.20f, 0.0f),
        "resize blocked with light grip");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabResizeArmed(true, 0.50f, 0.75f),
        "resize blocked while stick moved");
    failed += expect(
        !vro::OverlayInputHandler::DesktopGrabResizeArmed(false, 0.50f, 0.0f),
        "resize blocked without trigger");

    vr::VRControllerState_t dpad_state{};
    dpad_state.ulButtonPressed = vr::ButtonMaskFromId(vr::k_EButton_DPad_Up);
    failed += expect(
        vro::OverlayInputHandler::IsDigitalStickInput(dpad_state, false),
        "dpad input blocked");

    failed += expect(
        vro::OverlayInputHandler::JoystickAxisIndexFromTypes(vive_axes) < 0,
        "vive has no joystick axis");
    failed += expect(
        vro::OverlayInputHandler::TriggerAxisIndexFromTypes(vive_axes) == 1,
        "vive trigger axis index");

    failed += expect(
        vro::ApplyHudParameterAtU(
            vro::HudParameter::ResetPlacement,
            0.75f,
            model,
            controller,
            0,
            display_mode,
            display_mode),
        "reset placement apply");

    if (failed == 0) {
        std::printf("PASS: overlay_input\n");
    }
    return failed > 0 ? 1 : 0;
}