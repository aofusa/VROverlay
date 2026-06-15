#include "OpenVRBridge/OverlayInputHandler.h"

#include <array>
#include <cmath>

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

bool OverlayInputHandler::RaycastHudPointer(
    vr::VROverlayHandle_t wrist_handle,
    uint32_t device_index,
    HudPointerSample& out) const noexcept {
    out = {};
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
    const float forward_x = -m.m[0][2];
    const float forward_y = -m.m[1][2];
    const float forward_z = -m.m[2][2];
    const float forward_len = std::sqrt(
        forward_x * forward_x + forward_y * forward_y + forward_z * forward_z);
    if (forward_len < 1e-4f) {
        return false;
    }

    vr::VROverlayIntersectionParams_t params{};
    params.vSource = {m.m[0][3], m.m[1][3], m.m[2][3]};
    params.vDirection = {
        forward_x / forward_len,
        forward_y / forward_len,
        forward_z / forward_len};
    params.eOrigin = vr::TrackingUniverseStanding;

    vr::VROverlayIntersectionResults_t results{};
    if (!vr::VROverlay()->ComputeOverlayIntersection(wrist_handle, &params, &results)) {
        return false;
    }

    out.valid = true;
    out.u = results.vUVs.v[0];
    out.v = results.vUVs.v[1];
    return true;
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