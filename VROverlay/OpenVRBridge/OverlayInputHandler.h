#pragma once

#include "OpenVRBridge/OverlayController.h"
#include "UI/WristHudLayout.h"

#include <openvr.h>
#include <cstddef>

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
    ControllerPoseSample pose{};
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

    [[nodiscard]] bool RaycastHudPointerBest(
        vr::VROverlayHandle_t wrist_handle,
        uint32_t left_device,
        uint32_t right_device,
        HudPointerSample& out,
        uint32_t& out_device) const noexcept;

    void UpdateGrab(
        OverlayController& controller,
        size_t overlay_index,
        const ControllerInputSample& input) noexcept;

private:
    ControllerPoseSample last_grab_pose_{};
    bool has_last_grab_pose_ = false;
};

}  // namespace vro