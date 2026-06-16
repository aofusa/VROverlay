#include "UI/WristHudLayout.h"

#include "OpenVRBridge/ControllerHandTelemetryTypes.h"
#include "Config/OverlayAttach.h"
#include "OpenVRBridge/OverlayController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <string>

namespace vro {
namespace {

constexpr std::array<HandAttachMode, 6> kAttachSliderOrder{
    HandAttachMode::RightPalm,
    HandAttachMode::RightDorsal,
    HandAttachMode::LeftPalm,
    HandAttachMode::LeftDorsal,
    HandAttachMode::WorldFixed,
    HandAttachMode::None,
};

void AddParameterRow(
    WristHudModel& model,
    HudParameter parameter,
    float y0,
    float y1) {
    model.rows.push_back({parameter, 0.04f, y0, 0.96f, y1});
}

void AddParameterRowForLine(
    WristHudModel& model,
    HudParameter parameter,
    size_t line_index) {
    float y0 = 0.0f;
    float y1 = 0.0f;
    HudLineRowUv(line_index, model.text_scale, y0, y1);
    AddParameterRow(model, parameter, y0, y1);
}

size_t AppendHudLine(WristHudModel& model, HudTextLine line) {
    const size_t index = model.lines.size();
    model.lines.push_back(std::move(line));
    return index;
}

int ClampBatteryPercent(float percent) noexcept {
    const float clamped = std::clamp(percent, 0.0f, 100.0f);
    return static_cast<int>(clamped + 0.5f);
}

void AppendBatteryLine(std::vector<std::wstring>& lines, const wchar_t* label, float percent) {
    wchar_t line[16]{};
    std::swprintf(line, 16, L"%s %d%%", label, ClampBatteryPercent(percent));
    lines.push_back(line);
}

}  // namespace

void HudLineRowUv(size_t line_index, uint32_t text_scale, float& y0, float& y1) noexcept {
    const uint32_t scale = text_scale > 0 ? text_scale : 1;
    const float line_advance = static_cast<float>(kHudTextLineAdvance * scale);
    const float top =
        static_cast<float>(kHudTextOriginY) + static_cast<float>(line_index) * line_advance;
    const float bottom = top + line_advance;
    y0 = top / kHudTextureVScale;
    y1 = bottom / kHudTextureVScale;
}

float HudLineCenterV(size_t line_index, uint32_t text_scale) noexcept {
    float y0 = 0.0f;
    float y1 = 0.0f;
    HudLineRowUv(line_index, text_scale, y0, y1);
    return (y0 + y1) * 0.5f;
}

std::vector<std::wstring> FormatBatteryLines(const BatterySnapshot& battery) {
    std::vector<std::wstring> lines;
    if (battery.system.present) {
        AppendBatteryLine(lines, L"SYS", battery.system.percent);
    }
    if (battery.hmd.present) {
        AppendBatteryLine(lines, L"HMD", battery.hmd.percent);
    }
    if (battery.left_controller.present) {
        AppendBatteryLine(lines, L"L", battery.left_controller.percent);
    }
    if (battery.right_controller.present) {
        AppendBatteryLine(lines, L"R", battery.right_controller.percent);
    }
    if (lines.empty()) {
        lines.push_back(L"BAT ---");
    }
    return lines;
}

std::wstring FormatMinimalHudStatusLine(
    const ClockState& clock,
    const BatterySnapshot& battery,
    bool show_time,
    bool show_battery) {
    std::wstring line;
    if (show_time) {
        line = clock.time_hhmm;
    }
    if (!show_battery) {
        return line;
    }

    bool any_battery = false;
    auto append_reading = [&](const wchar_t* label, const VrBatteryReading& reading) {
        if (!reading.present) {
            return;
        }
        any_battery = true;
        wchar_t part[16]{};
        std::swprintf(part, 16, L"%s%d%%", label, ClampBatteryPercent(reading.percent));
        if (!line.empty()) {
            line.push_back(L' ');
        }
        line += part;
    };

    if (battery.system.present) {
        any_battery = true;
        wchar_t part[16]{};
        std::swprintf(part, 16, L"SYS%d%%", ClampBatteryPercent(battery.system.percent));
        if (!line.empty()) {
            line.push_back(L' ');
        }
        line += part;
    }
    append_reading(L"HMD", battery.hmd);
    append_reading(L"L", battery.left_controller);
    append_reading(L"R", battery.right_controller);

    if (!any_battery) {
        if (!line.empty()) {
            line.push_back(L' ');
        }
        line += L"BAT---";
    }
    return line;
}

bool IsHudSliderParameter(HudParameter parameter) noexcept {
    switch (parameter) {
        case HudParameter::Attach:
        case HudParameter::Opacity:
        case HudParameter::HudPanel:
        case HudParameter::ResetPlacement:
            return true;
        default:
            return false;
    }
}

bool IsGlyphSupported(wchar_t ch) noexcept {
    if (ch >= L'0' && ch <= L'9') {
        return true;
    }
    if (ch >= L'A' && ch <= L'Z') {
        return true;
    }
    switch (ch) {
        case L':':
        case L'%':
        case L'+':
        case L'-':
        case L' ':
        case L'[':
        case L']':
        case L'>':
            return true;
        default:
            return false;
    }
}

float NormalizeSliderU(const HudParameterRow& row, float u) noexcept {
    const float width = row.x1 - row.x0;
    if (width <= 0.0f) {
        return 0.0f;
    }
    return std::clamp((u - row.x0) / width, 0.0f, 1.0f);
}

float SliderUForOpacity(float opacity) noexcept {
    return std::clamp(opacity, 0.0f, 1.0f);
}

HandAttachMode AttachModeAtSliderU(float normalized_u) noexcept {
    const float t = std::clamp(normalized_u, 0.0f, 0.999f);
    const int index = static_cast<int>(t * static_cast<float>(kAttachSliderOrder.size()));
    const int clamped = index > 5 ? 5 : index;
    return kAttachSliderOrder[static_cast<size_t>(clamped)];
}

float SliderUForAttach(HandAttachMode mode) noexcept {
    for (size_t i = 0; i < kAttachSliderOrder.size(); ++i) {
        if (kAttachSliderOrder[i] == mode) {
            return (static_cast<float>(i) + 0.5f) / static_cast<float>(kAttachSliderOrder.size());
        }
    }
    return 0.0f;
}

const HudParameterRow* FindHudParameterRow(
    const WristHudModel& model,
    HudParameter parameter) noexcept {
    for (const auto& row : model.rows) {
        if (row.parameter == parameter) {
            return &row;
        }
    }
    return nullptr;
}

float WristHudWidthMeters(float base_width_meters, WristHudDisplayMode display_mode) noexcept {
    if (display_mode == WristHudDisplayMode::Minimal) {
        return base_width_meters * kWristHudMinimalWidthScale;
    }
    return base_width_meters;
}

bool ApplyHudParameterAtU(
    HudParameter parameter,
    float u,
    const WristHudModel& model,
    OverlayController& controller,
    size_t overlay_index,
    WristHudDisplayMode display_mode,
    WristHudDisplayMode& out_display_mode) noexcept {
    if (overlay_index >= controller.Count()) {
        return false;
    }
    const auto* row = FindHudParameterRow(model, parameter);
    if (!row) {
        return false;
    }

    const float t = NormalizeSliderU(*row, u);
    auto& state = controller.MutableState(overlay_index);
    switch (parameter) {
        case HudParameter::Visible: {
            const bool next = t >= 0.5f;
            if (state.visible == next) {
                return false;
            }
            state.visible = next;
            return true;
        }
        case HudParameter::Attach: {
            const auto next = AttachModeAtSliderU(t);
            if (state.attach == next) {
                return false;
            }
            state.attach = next;
            OverlayController::ApplyAttachPlacementDefaults(state);
            return true;
        }
        case HudParameter::Opacity:
            if (std::abs(state.opacity - t) < 0.002f) {
                return false;
            }
            state.opacity = t;
            return true;
        case HudParameter::GrabMove:
            return false;
        case HudParameter::ResetPlacement:
            if (t < 0.5f) {
                return false;
            }
            return controller.ResetOverlayPlacement(overlay_index);
        case HudParameter::HudPanel:
            out_display_mode = t >= 0.5f ? WristHudDisplayMode::Full : WristHudDisplayMode::Minimal;
            return out_display_mode != display_mode;
        case HudParameter::OpenSettings:
            if (t < 0.5f) {
                return false;
            }
            out_display_mode = WristHudDisplayMode::Full;
            return display_mode != WristHudDisplayMode::Full;
        case HudParameter::None:
            break;
    }
    return false;
}

bool ApplyHudParameterToggle(
    HudParameter parameter,
    const WristHudModel& model,
    OverlayController& controller,
    size_t overlay_index,
    WristHudDisplayMode display_mode,
    WristHudDisplayMode& out_display_mode) noexcept {
    if (overlay_index >= controller.Count()) {
        return false;
    }
    if (!FindHudParameterRow(model, parameter)) {
        return false;
    }

    auto& state = controller.MutableState(overlay_index);
    switch (parameter) {
        case HudParameter::Visible:
            state.visible = !state.visible;
            return true;
        default:
            break;
    }
    (void)display_mode;
    (void)out_display_mode;
    return false;
}

WristHudModel BuildMinimalWristHudModel(
    const ClockState& clock,
    const BatterySnapshot& battery,
    const OverlayController& controller,
    size_t selected_overlay,
    bool show_battery,
    bool show_time) {
    WristHudModel model;
    if (selected_overlay >= controller.Count()) {
        selected_overlay = 0;
    }
    model.selected_overlay = selected_overlay;
    model.text_scale = kHudMinimalTextScale;

    const auto& state = controller.State(selected_overlay);

    const auto status_line = FormatMinimalHudStatusLine(clock, battery, show_time, show_battery);
    if (!status_line.empty()) {
        AppendHudLine(model, {status_line});
    }

    const size_t visible_line = AppendHudLine(
        model, {state.visible ? L"VISIBLE ON" : L"VISIBLE OFF"});
    const size_t settings_line = AppendHudLine(model, {L"SETTINGS"});

    AddParameterRowForLine(model, HudParameter::Visible, visible_line);
    AddParameterRowForLine(model, HudParameter::OpenSettings, settings_line);

    return model;
}

WristHudModel BuildWristHudModel(
    const ClockState& clock,
    const BatterySnapshot& battery,
    const OverlayController& controller,
    const std::wstring& overlay_name,
    size_t selected_overlay,
    WristHudDisplayMode display_mode,
    bool show_battery,
    bool show_time,
    const ControllerHudTelemetry& telemetry) {
    WristHudModel model;
    if (controller.Count() == 0) {
        model.lines.push_back({L"NO OVERLAY"});
        return model;
    }
    if (selected_overlay >= controller.Count()) {
        selected_overlay = 0;
    }
    if (display_mode == WristHudDisplayMode::Minimal) {
        return BuildMinimalWristHudModel(
            clock, battery, controller, selected_overlay, show_battery, show_time);
    }

    (void)overlay_name;
    model.selected_overlay = selected_overlay;

    const auto& state = controller.State(selected_overlay);

    if (show_time) {
        AppendHudLine(model, {clock.time_hhmm});
    }
    if (show_battery) {
        for (const auto& line : FormatBatteryLines(battery)) {
            AppendHudLine(model, {line});
        }
    }

    if (telemetry.left.connected) {
        AppendHudLine(model, {FormatControllerHandHudLine(L'L', telemetry.left)});
    }
    if (telemetry.right.connected) {
        AppendHudLine(model, {FormatControllerHandHudLine(L'R', telemetry.right)});
    }

    const size_t visible_line =
        AppendHudLine(model, {state.visible ? L"VISIBLE ON" : L"VISIBLE OFF"});
    const size_t attach_line =
        AppendHudLine(model, {std::wstring(L"ATTACH ") + HandAttachToString(state.attach)});

    wchar_t opacity_line[24]{};
    const int opacity_pct = static_cast<int>(state.opacity * 100.0f + 0.5f);
    std::swprintf(opacity_line, 24, L"OPACITY %02d%%", opacity_pct);
    const size_t opacity_line_index = AppendHudLine(model, {opacity_line});

    const size_t move_line =
        AppendHudLine(model, {state.grab_active ? L"GRIPPING" : L"GRIP MOVE"});
    const size_t hud_line = AppendHudLine(model, {L"HUD MIN"});
    const size_t reset_line = AppendHudLine(model, {L"RESET ALL OFF"});

    AddParameterRowForLine(model, HudParameter::Visible, visible_line);
    AddParameterRowForLine(model, HudParameter::Attach, attach_line);
    AddParameterRowForLine(model, HudParameter::Opacity, opacity_line_index);
    AddParameterRowForLine(model, HudParameter::GrabMove, move_line);
    AddParameterRowForLine(model, HudParameter::HudPanel, hud_line);
    AddParameterRowForLine(model, HudParameter::ResetPlacement, reset_line);

    return model;
}

HudParameter HitTestHudParameter(const WristHudModel& model, float u, float v) noexcept {
    for (const auto& row : model.rows) {
        if (u >= row.x0 && u <= row.x1 && v >= row.y0 && v <= row.y1) {
            return row.parameter;
        }
    }
    return HudParameter::None;
}

}  // namespace vro