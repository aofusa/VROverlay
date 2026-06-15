#include "UI/WristHudLayout.h"

#include "Config/OverlayAttach.h"

#include <cwchar>
#include <string>

namespace vro {
namespace {

void AddButtonRegion(
    WristHudModel& model,
    HudButton button,
    float x0,
    float y0,
    float x1,
    float y1) {
    model.buttons.push_back({button, x0, y0, x1, y1});
}

std::wstring OverlayShortName(const std::wstring& name) {
    std::wstring out;
    out.reserve(name.size());
    for (wchar_t ch : name) {
        if ((ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z') ||
            (ch >= L'0' && ch <= L'9')) {
            if (ch >= L'a' && ch <= L'z') {
                ch = static_cast<wchar_t>(ch - L'a' + L'A');
            }
            out.push_back(ch);
        }
    }
    if (out.empty()) {
        out = L"OVL";
    }
    if (out.size() > 8) {
        out.resize(8);
    }
    return out;
}

}  // namespace

std::wstring FormatBatteryLine(const BatteryState& battery) {
    if (!battery.present) {
        return L"BAT ---";
    }
    wchar_t line[16]{};
    const int pct = static_cast<int>(battery.percent + 0.5f);
    if (battery.charging) {
        std::swprintf(line, 16, L"BAT +%02d%%", pct);
    } else {
        std::swprintf(line, 16, L"BAT %02d%%", pct);
    }
    return line;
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
            return true;
        default:
            return false;
    }
}

WristHudModel BuildWristHudModel(
    const ClockState& clock,
    const BatteryState& battery,
    const OverlayController& controller,
    const std::wstring& overlay_name,
    size_t selected_overlay,
    bool hud_enabled,
    bool show_battery,
    bool show_time) {
    WristHudModel model;
    if (controller.Count() == 0) {
        model.lines.push_back({L"NO OVERLAY"});
        return model;
    }
    if (selected_overlay >= controller.Count()) {
        selected_overlay = 0;
    }
    model.selected_overlay = selected_overlay;

    const auto& state = controller.State(selected_overlay);

    if (show_time) {
        model.lines.push_back({clock.time_hhmm});
    }
    if (show_battery) {
        model.lines.push_back({FormatBatteryLine(battery)});
    }

    model.lines.push_back({OverlayShortName(overlay_name)});

    const std::wstring vis = state.visible ? L"[V] ON" : L"[V] OFF";
    model.lines.push_back({vis});

    const std::wstring attach = std::wstring(L"[A] ") + HandAttachToString(state.attach);
    model.lines.push_back({attach});

    wchar_t opacity_line[24]{};
    const int opacity_pct = static_cast<int>(state.opacity * 100.0f + 0.5f);
    std::swprintf(opacity_line, 24, L"[O-] %02d%% [O+]", opacity_pct);
    model.lines.push_back({opacity_line});

    const std::wstring grab = state.grab_active ? L"[G] MOVE ON" : L"[G] MOVE OFF";
    model.lines.push_back({grab});

    const std::wstring hud = hud_enabled ? L"[H] HUD ON" : L"[H] HUD OFF";
    model.lines.push_back({hud});

    model.lines.push_back({L"TRIG TAP GRIP DRAG"});

    constexpr float left = 0.04f;
    constexpr float right = 0.96f;
    constexpr float row_h = 0.10f;
    constexpr float panel_top = 0.42f;
    float row = panel_top;
    AddButtonRegion(model, HudButton::ToggleVisible, left, row, right, row + row_h);
    row += row_h;
    AddButtonRegion(model, HudButton::CycleAttach, left, row, right, row + row_h);
    row += row_h;
    AddButtonRegion(model, HudButton::OpacityDown, left, row, 0.48f, row + row_h);
    AddButtonRegion(model, HudButton::OpacityUp, 0.52f, row, right, row + row_h);
    row += row_h;
    AddButtonRegion(model, HudButton::BeginGrab, left, row, right, row + row_h);
    row += row_h;
    AddButtonRegion(model, HudButton::ToggleHud, left, row, right, row + row_h);

    return model;
}

HudButton HitTestHudButton(const WristHudModel& model, float u, float v) noexcept {
    for (const auto& region : model.buttons) {
        if (u >= region.x0 && u <= region.x1 && v >= region.y0 && v <= region.y1) {
            return region.button;
        }
    }
    return HudButton::None;
}

}  // namespace vro