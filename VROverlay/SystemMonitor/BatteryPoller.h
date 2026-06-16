#pragma once

#include <cstdint>

namespace vro {

struct BatteryState {
    bool present = false;
    bool charging = false;
    float percent = 0.0f;
};

struct VrBatteryReading {
    bool present = false;
    float percent = 0.0f;
};

struct BatterySnapshot {
    BatteryState system{};
    VrBatteryReading hmd{};
    VrBatteryReading left_controller{};
    VrBatteryReading right_controller{};
};

class BatteryPoller {
public:
    BatteryState Poll() noexcept;
    void PollVrDevices() noexcept;
    [[nodiscard]] BatteryState Cached() const noexcept { return snapshot_.system; }
    [[nodiscard]] BatterySnapshot CachedSnapshot() const noexcept { return snapshot_; }

private:
    BatterySnapshot snapshot_{};
};

}  // namespace vro