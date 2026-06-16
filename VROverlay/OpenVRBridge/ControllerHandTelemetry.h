#pragma once

#include "OpenVRBridge/ControllerHandTelemetryTypes.h"

#include <openvr.h>
#include <cstdint>

namespace vro {

class OverlayInputHandler;

class ControllerHandTelemetry {
public:
    void TryInitializeFromExeDirectory() noexcept;
    void Update() noexcept;
    [[nodiscard]] ControllerHudTelemetry Poll(
        uint32_t left_device,
        uint32_t right_device,
        OverlayInputHandler& input) const noexcept;

private:
    [[nodiscard]] bool ReadFingerCurl(bool left_hand, std::array<float, 5>& out_curl) const noexcept;
    [[nodiscard]] static bool IsIndexController(uint32_t device_index) noexcept;

    bool initialized_ = false;
    bool available_ = false;
    vr::VRActionSetHandle_t action_set_ = vr::k_ulInvalidActionSetHandle;
    vr::VRActionHandle_t skeleton_left_action_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t skeleton_right_action_ = vr::k_ulInvalidActionHandle;
};

}  // namespace vro