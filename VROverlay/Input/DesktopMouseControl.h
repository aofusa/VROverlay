#pragma once

#include "CaptureEngine/MonitorInfo.h"

namespace vro {

class DesktopMouseControl {
public:
    void SetMonitorRect(const MonitorDesktopRect& rect) noexcept;
    void UpdatePointer(float u, float v, bool trigger_pressed) noexcept;
    void ResetPointer() noexcept;
    [[nodiscard]] bool IsTracking() const noexcept { return tracking_; }
    [[nodiscard]] bool IsMouseDown() const noexcept { return mouse_down_; }

private:
    void MoveToNormalized(float u, float v) noexcept;
    void SetLeftButton(bool down) noexcept;

    MonitorDesktopRect rect_{};
    bool trigger_was_pressed_ = false;
    bool mouse_down_ = false;
    bool tracking_ = false;
};

}  // namespace vro