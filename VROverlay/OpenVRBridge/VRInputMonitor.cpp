#include "OpenVRBridge/VRInputMonitor.h"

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
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(),
        vr::k_unMaxTrackedDeviceCount);
    const auto& pose = poses[left];
    if (!pose.bPoseIsValid) {
        return false;
    }

    const float up_y = pose.mDeviceToAbsoluteTracking.m[1][1];
    wrist_flipped_ = up_y > 0.5f;
    return true;
}

}  // namespace vro