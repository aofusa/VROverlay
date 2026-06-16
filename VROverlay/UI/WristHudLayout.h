#pragma once

#include "Config/ConfigManager.h"
#include "OpenVRBridge/ControllerHandTelemetryTypes.h"
#include "OpenVRBridge/OverlayController.h"
#include "SystemMonitor/BatteryPoller.h"
#include "SystemMonitor/ClockReader.h"

#include <cstddef>
#include <string>
#include <vector>

namespace vro {

struct HudTextLine {
    std::wstring text;
    float y_offset = 0.0f;
};

enum class HudParameter {
    None,
    Visible,
    Attach,
    Opacity,
    GrabMove,
    HudPanel,
    OpenSettings,
    ResetPlacement,
};

struct HudParameterRow {
    HudParameter parameter = HudParameter::None;
    float x0 = 0.04f;
    float y0 = 0.0f;
    float x1 = 0.96f;
    float y1 = 0.0f;
};

struct HudPointerSample {
    bool valid = false;
    float u = 0.0f;
    float v = 0.0f;
};

struct HudPointerVisual {
    bool pointer_valid = false;
    float pointer_u = 0.0f;
    float pointer_v = 0.0f;
    HudParameter hover = HudParameter::None;
    HudParameter active = HudParameter::None;
    float slider_u = 0.0f;
};

struct WristHudModel {
    std::vector<HudTextLine> lines;
    std::vector<HudParameterRow> rows;
    size_t selected_overlay = 0;
    uint32_t text_scale = 1;
};

constexpr uint32_t kHudTextureHeight = 256;
constexpr uint32_t kHudTextOriginY = 8;
constexpr uint32_t kHudTextLineAdvance = 16;
constexpr float kHudTextureVScale = 255.0f;
constexpr float kWristHudMinimalWidthScale = 0.25f;
constexpr uint32_t kHudMinimalTextScale = 4;

void HudLineRowUv(size_t line_index, uint32_t text_scale, float& y0, float& y1) noexcept;
[[nodiscard]] float HudLineCenterV(size_t line_index, uint32_t text_scale = 1) noexcept;

[[nodiscard]] std::vector<std::wstring> FormatBatteryLines(const BatterySnapshot& battery);
[[nodiscard]] std::wstring FormatMinimalHudStatusLine(
    const ClockState& clock,
    const BatterySnapshot& battery,
    bool show_time,
    bool show_battery);
[[nodiscard]] bool IsHudSliderParameter(HudParameter parameter) noexcept;
[[nodiscard]] WristHudModel BuildWristHudModel(
    const ClockState& clock,
    const BatterySnapshot& battery,
    const OverlayController& controller,
    const std::wstring& overlay_name,
    size_t selected_overlay,
    WristHudDisplayMode display_mode,
    bool show_battery,
    bool show_time,
    const ControllerHudTelemetry& telemetry = {});
[[nodiscard]] float WristHudWidthMeters(
    float base_width_meters,
    WristHudDisplayMode display_mode) noexcept;
[[nodiscard]] HudParameter HitTestHudParameter(const WristHudModel& model, float u, float v) noexcept;
[[nodiscard]] const HudParameterRow* FindHudParameterRow(
    const WristHudModel& model,
    HudParameter parameter) noexcept;
[[nodiscard]] float NormalizeSliderU(const HudParameterRow& row, float u) noexcept;
[[nodiscard]] float SliderUForOpacity(float opacity) noexcept;
[[nodiscard]] float SliderUForAttach(HandAttachMode mode) noexcept;
[[nodiscard]] HandAttachMode AttachModeAtSliderU(float normalized_u) noexcept;
[[nodiscard]] bool ApplyHudParameterAtU(
    HudParameter parameter,
    float u,
    const WristHudModel& model,
    OverlayController& controller,
    size_t overlay_index,
    WristHudDisplayMode display_mode,
    WristHudDisplayMode& out_display_mode) noexcept;
[[nodiscard]] bool ApplyHudParameterToggle(
    HudParameter parameter,
    const WristHudModel& model,
    OverlayController& controller,
    size_t overlay_index,
    WristHudDisplayMode display_mode,
    WristHudDisplayMode& out_display_mode) noexcept;
[[nodiscard]] bool IsGlyphSupported(wchar_t ch) noexcept;

}  // namespace vro