#pragma once

#include <openvr.h>

namespace vro::vrctrl {

inline bool IsConnectedController(uint32_t index) {
    if (vr::VRSystem()->GetTrackedDeviceClass(index) != vr::TrackedDeviceClass_Controller) {
        return false;
    }
    return vr::VRSystem()->IsTrackedDeviceConnected(index);
}

inline uint32_t FindControllerByRole(vr::ETrackedControllerRole role) {
    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (!IsConnectedController(i)) {
            continue;
        }
        if (vr::VRSystem()->GetControllerRoleForTrackedDeviceIndex(i) == role) {
            return i;
        }
    }
    return vr::k_unTrackedDeviceIndexInvalid;
}

inline uint32_t FindOtherController(uint32_t exclude) {
    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (i == exclude) {
            continue;
        }
        if (IsConnectedController(i)) {
            return i;
        }
    }
    return vr::k_unTrackedDeviceIndexInvalid;
}

inline uint32_t FindLeftController() {
    const uint32_t by_role = FindControllerByRole(vr::TrackedControllerRole_LeftHand);
    if (by_role != vr::k_unTrackedDeviceIndexInvalid) {
        return by_role;
    }

    uint32_t first = vr::k_unTrackedDeviceIndexInvalid;
    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (!IsConnectedController(i)) {
            continue;
        }
        if (first == vr::k_unTrackedDeviceIndexInvalid) {
            first = i;
            continue;
        }
        return first;
    }
    return first;
}

inline uint32_t FindRightController() {
    const uint32_t by_role = FindControllerByRole(vr::TrackedControllerRole_RightHand);
    if (by_role != vr::k_unTrackedDeviceIndexInvalid) {
        return by_role;
    }

    const uint32_t left = FindControllerByRole(vr::TrackedControllerRole_LeftHand);
    if (left != vr::k_unTrackedDeviceIndexInvalid) {
        return FindOtherController(left);
    }

    uint32_t last = vr::k_unTrackedDeviceIndexInvalid;
    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (!IsConnectedController(i)) {
            continue;
        }
        if (last != vr::k_unTrackedDeviceIndexInvalid) {
            return i;
        }
        last = i;
    }
    return vr::k_unTrackedDeviceIndexInvalid;
}

}  // namespace vro::vrctrl