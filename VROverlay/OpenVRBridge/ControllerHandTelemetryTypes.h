#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace vro {

struct ControllerHandHudSample {
    bool connected = false;
    float grip_value = 0.0f;
    bool index_fingers_valid = false;
    std::array<float, 5> finger_curl{};
};

struct ControllerHudTelemetry {
    ControllerHandHudSample left;
    ControllerHandHudSample right;
};

[[nodiscard]] std::wstring FormatControllerHandHudLine(
    wchar_t side_label,
    const ControllerHandHudSample& sample) noexcept;

}  // namespace vro