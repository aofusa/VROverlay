#include "UI/WristHudLayout.h"

#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_wrist_hud_layout() {
    int failed = 0;

    vro::BatteryState absent{};
    failed += expect(vro::FormatBatteryLine(absent) == L"BAT ---", "battery absent label");

    vro::BatteryState battery{.present = true, .charging = true, .percent = 87.0f};
    failed += expect(vro::FormatBatteryLine(battery) == L"BAT +87%", "battery charging label");

    std::vector<vro::OverlayConfig> configs(1);
    configs[0].name = L"MainDesktop";
    configs[0].opacity = 0.75f;
    configs[0].hand_attach = vro::HandAttachMode::RightPalm;

    vro::OverlayController controller;
    controller.Configure(configs);

    vro::ClockState clock{.time_hhmm = L"12:34"};
    const auto model = vro::BuildWristHudModel(
        clock, battery, controller, L"MainDesktop", 0, true, true, true);

    failed += expect(!model.lines.empty(), "hud lines");
    failed += expect(model.lines[0].text == L"12:34", "clock line");
    failed += expect(!model.rows.empty(), "hud parameter rows");
    failed += expect(model.lines.back().text == L"AIM POINT TRIG SLIDE", "hud help line");

    const auto hit_visible = vro::HitTestHudParameter(model, 0.5f, vro::HudLineCenterV(3));
    failed += expect(hit_visible == vro::HudParameter::Visible, "visible row hit");

    const auto hit_hud = vro::HitTestHudParameter(model, 0.5f, vro::HudLineCenterV(7));
    failed += expect(hit_hud == vro::HudParameter::HudPanel, "hud row hit");

    const auto hit_reset = vro::HitTestHudParameter(model, 0.5f, vro::HudLineCenterV(8));
    failed += expect(hit_reset == vro::HudParameter::ResetPlacement, "reset row hit");

    failed += expect(vro::IsGlyphSupported(L'M'), "glyph M supported");
    failed += expect(!vro::IsGlyphSupported(L'@'), "glyph @ unsupported");

    if (failed == 0) {
        std::printf("PASS: wrist_hud_layout\n");
    }
    return failed > 0 ? 1 : 0;
}