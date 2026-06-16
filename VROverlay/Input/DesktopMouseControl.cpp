#include "Input/DesktopMouseControl.h"

#include <Windows.h>

#include <algorithm>

namespace vro {
namespace {

int32_t MapAxis(float normalized, int32_t span) noexcept {
    if (span <= 1) {
        return 0;
    }
    const float clamped = std::clamp(normalized, 0.0f, 1.0f);
    return static_cast<int32_t>(clamped * static_cast<float>(span - 1) + 0.5f);
}

}  // namespace

void DesktopMouseControl::SetMonitorRect(const MonitorDesktopRect& rect) noexcept {
    rect_ = rect;
}

void DesktopMouseControl::MoveToNormalized(float u, float v) noexcept {
    if (rect_.width <= 0 || rect_.height <= 0) {
        return;
    }
    const int32_t x = rect_.left + MapAxis(u, rect_.width);
    const int32_t y = rect_.top + MapAxis(v, rect_.height);
    SetCursorPos(x, y);
}

void DesktopMouseControl::SetLeftButton(bool down) noexcept {
    if (mouse_down_ == down) {
        return;
    }
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    SendInput(1, &input, sizeof(INPUT));
    mouse_down_ = down;
}

void DesktopMouseControl::UpdatePointer(float u, float v, bool trigger_pressed) noexcept {
    if (trigger_pressed) {
        tracking_ = true;
    }

    if (tracking_) {
        MoveToNormalized(u, v);
    }

    if (trigger_pressed) {
        if (!trigger_was_pressed_) {
            SetLeftButton(true);
        }
    } else if (trigger_was_pressed_) {
        SetLeftButton(false);
    }
    trigger_was_pressed_ = trigger_pressed;
}

void DesktopMouseControl::ResetPointer() noexcept {
    tracking_ = false;
    if (trigger_was_pressed_ || mouse_down_) {
        SetLeftButton(false);
    }
    trigger_was_pressed_ = false;
}

}  // namespace vro