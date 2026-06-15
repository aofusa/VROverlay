#include "OpenVRBridge/OverlayInputHandler.h"

#include <array>

namespace vro {

ControllerPoseSample ExtractPosition(const vr::TrackedDevicePose_t& pose) noexcept {
    ControllerPoseSample sample{};
    if (!pose.bPoseIsValid) {
        return sample;
    }
    sample.valid = true;
    sample.x = pose.mDeviceToAbsoluteTracking.m[0][3];
    sample.y = pose.mDeviceToAbsoluteTracking.m[1][3];
    sample.z = pose.mDeviceToAbsoluteTracking.m[2][3];
    return sample;
}

ControllerPoseSample ComputeDelta(
    const ControllerPoseSample& previous,
    const ControllerPoseSample& current) noexcept {
    ControllerPoseSample delta{};
    if (!previous.valid || !current.valid) {
        return delta;
    }
    delta.valid = true;
    delta.x = current.x - previous.x;
    delta.y = current.y - previous.y;
    delta.z = current.z - previous.z;
    return delta;
}

void OverlayInputHandler::Reset() noexcept {
    last_grab_pose_ = {};
    has_last_grab_pose_ = false;
}

bool OverlayInputHandler::PollController(
    uint32_t device_index,
    ControllerInputSample& out) const noexcept {
    if (!vr::VRSystem() || device_index == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
    }
    if (!vr::VRSystem()->IsTrackedDeviceConnected(device_index)) {
        return false;
    }

    vr::VRControllerState_t state{};
    if (!vr::VRSystem()->GetControllerState(device_index, &state, sizeof(state))) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);

    out.trigger_pressed =
        (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0;
    out.grip_pressed =
        (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
    out.pose = ExtractPosition(poses[device_index]);
    return out.pose.valid;
}

bool OverlayInputHandler::RaycastWristHud(
    vr::VROverlayHandle_t wrist_handle,
    uint32_t device_index,
    float& out_u,
    float& out_v) const noexcept {
    if (!vr::VROverlay() || wrist_handle == vr::k_ulOverlayHandleInvalid ||
        device_index == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
    const auto& pose = poses[device_index];
    if (!pose.bPoseIsValid) {
        return false;
    }

    const auto& m = pose.mDeviceToAbsoluteTracking;
    vr::VROverlayIntersectionParams_t params{};
    params.vSource = {
        m.m[0][3] + m.m[0][2] * -0.02f,
        m.m[1][3] + m.m[1][2] * -0.02f,
        m.m[2][3] + m.m[2][2] * -0.02f};
    params.vDirection = {-m.m[0][2], -m.m[1][2], -m.m[2][2]};
    params.eOrigin = vr::TrackingUniverseStanding;

    vr::VROverlayIntersectionResults_t results{};
    if (!vr::VROverlay()->ComputeOverlayIntersection(wrist_handle, &params, &results)) {
        return false;
    }
    out_u = results.vUVs.v[0];
    out_v = results.vUVs.v[1];
    return true;
}

void OverlayInputHandler::HandleHudButton(
    HudButton button,
    OverlayController& controller,
    size_t overlay_index) noexcept {
    switch (button) {
        case HudButton::ToggleVisible:
            controller.ToggleVisible(overlay_index);
            break;
        case HudButton::OpacityUp:
            controller.AdjustOpacity(overlay_index, 0.05f);
            break;
        case HudButton::OpacityDown:
            controller.AdjustOpacity(overlay_index, -0.05f);
            break;
        case HudButton::CycleAttach:
            controller.CycleAttachMode(overlay_index);
            break;
        case HudButton::BeginGrab: {
            auto& state = controller.MutableState(overlay_index);
            if (state.grab_active) {
                controller.EndGrab(overlay_index);
                Reset();
            } else {
                controller.BeginGrab(overlay_index);
                has_last_grab_pose_ = false;
            }
            break;
        }
        case HudButton::None:
            break;
    }
}

void OverlayInputHandler::UpdateGrab(
    OverlayController& controller,
    size_t overlay_index,
    const ControllerInputSample& input) noexcept {
    auto& state = controller.MutableState(overlay_index);
    if (!state.grab_active) {
        has_last_grab_pose_ = false;
        return;
    }
    if (!input.grip_pressed) {
        controller.EndGrab(overlay_index);
        Reset();
        return;
    }
    if (!input.pose.valid) {
        return;
    }
    if (has_last_grab_pose_) {
        const auto delta = ComputeDelta(last_grab_pose_, input.pose);
        if (delta.valid) {
            controller.ApplyGrabDelta(overlay_index, delta.x, delta.y, delta.z);
        }
    }
    last_grab_pose_ = input.pose;
    has_last_grab_pose_ = true;
}

}  // namespace vro