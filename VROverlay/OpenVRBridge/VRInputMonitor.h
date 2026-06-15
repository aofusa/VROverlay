#pragma once

#include <atomic>
#include <openvr.h>

namespace vro {

class VRInputMonitor {
public:
    bool Initialize();
    void Shutdown();

    bool Update();
    [[nodiscard]] bool WristFlipped() const noexcept { return wrist_flipped_.load(); }
    [[nodiscard]] bool IsAvailable() const noexcept { return available_.load(); }

private:
    std::atomic<bool> wrist_flipped_{false};
    std::atomic<bool> available_{false};
    uint32_t left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    uint32_t right_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    bool left_warned_ = false;
    bool right_warned_ = false;
    bool pose_warned_ = false;
};

}  // namespace vro