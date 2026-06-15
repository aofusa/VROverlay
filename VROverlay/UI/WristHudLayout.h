#pragma once

#include "GPU/WristHUDRenderer.h"
#include "OpenVRBridge/OverlayController.h"
#include "SystemMonitor/BatteryPoller.h"
#include "SystemMonitor/ClockReader.h"

#include <cstddef>
#include <string>
#include <vector>

namespace vro {

enum class HudButton {
    None,
    ToggleVisible,
    OpacityUp,
    OpacityDown,
    CycleAttach,
    BeginGrab,
    ToggleHud,
};

struct HudButtonRegion {
    HudButton button = HudButton::None;
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

struct WristHudModel {
    std::vector<HudTextLine> lines;
    std::vector<HudButtonRegion> buttons;
    size_t selected_overlay = 0;
};

[[nodiscard]] std::wstring FormatBatteryLine(const BatteryState& battery);
[[nodiscard]] WristHudModel BuildWristHudModel(
    const ClockState& clock,
    const BatteryState& battery,
    const OverlayController& controller,
    const std::wstring& overlay_name,
    size_t selected_overlay,
    bool hud_enabled,
    bool show_battery,
    bool show_time);
[[nodiscard]] HudButton HitTestHudButton(const WristHudModel& model, float u, float v) noexcept;
[[nodiscard]] bool IsGlyphSupported(wchar_t ch) noexcept;

}  // namespace vro