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
};

}  // namespace vro