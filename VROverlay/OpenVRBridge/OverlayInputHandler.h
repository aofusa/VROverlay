#pragma once

#include "OpenVRBridge/OverlayController.h"
#include "UI/WristHudLayout.h"

#include <openvr.h>
#include <array>
#include <cstddef>
#include <cstdint>

namespace vro {

struct ControllerPoseSample {
    bool valid = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct ControllerInputSample {
    bool trigger_pressed = false;
    bool grip_pressed = false;
    float grip_value = 0.0f;
    float trigger_value = 0.0f;
    float joystick_y = 0.0f;
    bool pose_valid = false;
    vr::HmdMatrix34_t pose_matrix{};
    ControllerPoseSample pose{};
};

enum class DesktopGrabAction {
    None,
    Begin,
    Update,
    Ended,
};

struct DesktopGrabUpdate {
    DesktopGrabAction action = DesktopGrabAction::None;
    uint32_t device_index = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t controller_pose{};
    bool transform_dirty = false;
    bool width_dirty = false;
};

[[nodiscard]] ControllerPoseSample ExtractPosition(const vr::TrackedDevicePose_t& pose) noexcept;
[[nodiscard]] ControllerPoseSample ComputeDelta(
    const ControllerPoseSample& previous,
    const ControllerPoseSample& current) noexcept;

class OverlayInputHandler {
public:
    void Reset() noexcept;

    [[nodiscard]] bool PollController(
        uint32_t device_index,
        ControllerInputSample& out) const noexcept;

    [[nodiscard]] bool RaycastHudPointer(
        vr::VROverlayHandle_t wrist_handle,
        uint32_t device_index,
        HudPointerSample& out) const noexcept;

    [[nodiscard]] bool RaycastOverlayPointer(
        vr::VROverlayHandle_t overlay_handle,
        float overlay_aspect,
        uint32_t device_index,
        HudPointerSample& out) const noexcept;

    [[nodiscard]] bool RaycastOverlayPointerBest(
        vr::VROverlayHandle_t overlay_handle,
        float overlay_aspect,
        uint32_t left_device,
        uint32_t right_device,
        HudPointerSample& out,
        uint32_t& out_device) const noexcept;

    [[nodiscard]] bool RaycastHudPointerBest(
        vr::VROverlayHandle_t wrist_handle,
        uint32_t left_device,
        uint32_t right_device,
        HudPointerSample& out,
        uint32_t& out_device) const noexcept;

    [[nodiscard]] DesktopGrabUpdate UpdateDesktopGrab(
        OverlayController& controller,
        size_t overlay_index,
        uint32_t left_device,
        uint32_t right_device,
        bool skip_left_grab_begin,
        bool left_pointer_valid,
        bool right_pointer_valid,
        uint32_t interaction_owner_device,
        bool passive_mouse_follow) noexcept;

    [[nodiscard]] static bool GripEngaged(float grip_value, bool was_engaged) noexcept;
    [[nodiscard]] static bool DesktopGrabBeginEligible(
        bool grip_edge,
        float grip_value,
        bool trigger_pressed,
        float trigger_value) noexcept;
    [[nodiscard]] static bool DesktopInteractionAllows(
        uint32_t device,
        uint32_t owner_device,
        bool passive_mouse_follow) noexcept;
    [[nodiscard]] static int AxisIndexFromTypes(
        const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types,
        vr::EVRControllerAxisType axis_type) noexcept;
    [[nodiscard]] static int JoystickAxisIndexFromTypes(
        const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types) noexcept;
    [[nodiscard]] static int TriggerAxisIndexFromTypes(
        const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types) noexcept;
    [[nodiscard]] static int ResolveJoystickAxisIndex(
        const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types,
        const char* controller_type) noexcept;
    [[nodiscard]] static bool IsDigitalStickInput(
        const vr::VRControllerState_t& state,
        bool joystick_on_trackpad_slot) noexcept;
    [[nodiscard]] static float ReadJoystickAxisY(
        const vr::VRControllerState_t& state,
        int joystick_axis,
        bool joystick_on_trackpad_slot) noexcept;
    [[nodiscard]] static bool DesktopGrabResizeArmed(
        bool trigger_pressed,
        float grip_value,
        float stick_y) noexcept;
    [[nodiscard]] bool LeftGripEngaged() const noexcept { return left_grip_engaged_; }
    [[nodiscard]] bool LeftGripWasEngaged() const noexcept { return left_grip_was_pressed_; }

private:
    [[nodiscard]] static float ApplyStickDeadzone(float value) noexcept;

    bool left_grip_engaged_ = false;
    bool right_grip_engaged_ = false;
    bool left_grip_was_pressed_ = false;
    bool right_grip_was_pressed_ = false;
};

}  // namespace vro