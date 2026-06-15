#include "OpenVRBridge/VRInputMonitor.h"
#include "include/ConsoleLog.h"

#include <array>

namespace vro {
namespace {

uint32_t FindLeftController() {
    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (vr::VRSystem()->GetTrackedDeviceClass(i) == vr::TrackedDeviceClass_Controller) {
            const auto role = vr::VRSystem()->GetControllerRoleForTrackedDeviceIndex(i);
            if (role == vr::TrackedControllerRole_LeftHand) {
                return i;
            }
        }
    }
    return vr::k_unTrackedDeviceIndexInvalid;
}

}  // namespace

bool VRInputMonitor::Initialize() {
    if (!vr::VR_IsHmdPresent() || !vr::VRSystem()) {
        return false;
    }
    available_ = true;
    return true;
}

void VRInputMonitor::Shutdown() {
    available_ = false;
}

bool VRInputMonitor::Update() {
    if (!available_) {
        return false;
    }

    const uint32_t left = FindLeftController();
    if (left == vr::k_unTrackedDeviceIndexInvalid) {
        if (left_controller_ != vr::k_unTrackedDeviceIndexInvalid) {
            log::Warn("VR input: left controller lost");
        } else if (!left_warned_) {
            log::Warn("VR input: left controller not assigned");
            left_warned_ = true;
        }
        left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
        wrist_flipped_ = false;
        return false;
    }

    if (left != left_controller_) {
        log::Info("VR input: left controller index %u", left);
        left_controller_ = left;
        left_warned_ = false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(),
        vr::k_unMaxTrackedDeviceCount);
    const auto& pose = poses[left];
    if (!pose.bPoseIsValid) {
        if (!pose_warned_) {
            log::Warn("VR input: left controller pose invalid");
            pose_warned_ = true;
        }
        return false;
    }
    pose_warned_ = false;

    const auto& m = pose.mDeviceToAbsoluteTracking;
    // Left-hand palm normal is typically -X in OpenVR controller space.
    const float palm_up_dot = -m.m[0][1];
    const bool flipped = palm_up_dot > 0.45f;
    if (flipped != wrist_flipped_.load()) {
        log::Info(
            "VR input: wrist HUD visibility %s (palm up dot=%.2f)",
            flipped ? "show" : "hide",
            palm_up_dot);
    }
    wrist_flipped_ = flipped;
    return true;
}

}  // namespace vro