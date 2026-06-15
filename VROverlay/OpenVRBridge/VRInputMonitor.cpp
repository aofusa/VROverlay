#include "OpenVRBridge/VRInputMonitor.h"
#include "OpenVRBridge/ControllerLookup.h"
#include "include/ConsoleLog.h"

#include <array>

namespace vro {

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

    const uint32_t left = vrctrl::FindLeftController();
    if (left == vr::k_unTrackedDeviceIndexInvalid) {
        if (left_controller_ != vr::k_unTrackedDeviceIndexInvalid) {
            log::Warn("VR input: left controller lost");
        } else if (!left_warned_) {
            log::Warn("VR input: left controller not assigned");
            left_warned_ = true;
        }
        left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
        wrist_flipped_ = false;
    } else {
        if (left != left_controller_) {
            log::Info("VR input: left controller index %u", left);
            left_controller_ = left;
            left_warned_ = false;
        }
    }

    const uint32_t right = vrctrl::FindRightController();
    if (right == vr::k_unTrackedDeviceIndexInvalid) {
        if (right_controller_ != vr::k_unTrackedDeviceIndexInvalid) {
            log::Warn("VR input: right controller lost");
        } else if (!right_warned_) {
            log::Warn("VR input: right controller not assigned");
            right_warned_ = true;
        }
        right_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    } else {
        if (right != right_controller_) {
            log::Info("VR input: right controller index %u", right);
            right_controller_ = right;
            right_warned_ = false;
        }
    }

    if (left == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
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