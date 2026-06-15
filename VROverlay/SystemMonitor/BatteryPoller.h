#pragma once

#include <atomic>
#include <cstdint>

namespace vro {

struct BatteryState {
    bool present = false;
    bool charging = false;
    float percent = 0.0f;
};

class BatteryPoller {
public:
    BatteryState Poll() noexcept;
    [[nodiscard]] BatteryState Cached() const noexcept { return cached_; }

private:
    BatteryState cached_{};
};

}  // namespace vro