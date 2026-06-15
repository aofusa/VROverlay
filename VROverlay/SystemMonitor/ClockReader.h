#pragma once

#include <cstdint>
#include <string>

namespace vro {

struct ClockState {
    uint32_t hour = 0;
    uint32_t minute = 0;
    uint32_t second = 0;
    std::wstring time_hhmm;
};

class ClockReader {
public:
    ClockState Poll() noexcept;
    [[nodiscard]] ClockState Cached() const noexcept { return cached_; }

private:
    ClockState cached_{};
};

}  // namespace vro