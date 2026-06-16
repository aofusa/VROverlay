#include "UI/WristHudLayout.h"

#include <cstdio>
#include <vector>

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

    vro::BatterySnapshot absent{};
    failed += expect(
        vro::FormatBatteryLines(absent) == std::vector<std::wstring>{L"BAT ---"},
        "battery absent label");

    vro::BatterySnapshot battery{};
    battery.system.present = true;
    battery.system.percent = 87.0f;
    const auto battery_lines = vro::FormatBatteryLines(battery);
    failed += expect(battery_lines.size() == 1, "single system battery line");
    failed += expect(battery_lines[0] == L"SYS 87%", "system battery label");

    const vro::ClockState clock{.time_hhmm = L"12:34"};
    failed += expect(
        vro::FormatMinimalHudStatusLine(clock, battery, true, true) == L"12:34 SYS87%",
        "minimal combined status line");
    failed += expect(
        vro::FormatMinimalHudStatusLine(clock, absent, true, true) == L"12:34 BAT---",
        "minimal status line without battery");

    failed += expect(
        vro::WristHudWidthMeters(0.18f, vro::WristHudDisplayMode::Minimal) == 0.045f,
        "minimal hud width scale");
    failed += expect(vro::kHudMinimalTextScale == 4, "minimal hud text scale");
    failed += expect(
        vro::WristHudWidthMeters(0.18f, vro::WristHudDisplayMode::Full) == 0.18f,
        "full hud width");

    std::vector<vro::OverlayConfig> configs(1);
    configs[0].name = L"MainDesktop";
    configs[0].opacity = 0.75f;
    configs[0].hand_attach = vro::HandAttachMode::RightPalm;

    vro::OverlayController controller;
    controller.Configure(configs);

    const auto full_model = vro::BuildWristHudModel(
        clock, battery, controller, L"MainDesktop", 0, vro::WristHudDisplayMode::Full, true, true);

    failed += expect(!full_model.lines.empty(), "hud lines");
    failed += expect(full_model.lines[0].text == L"12:34", "clock line");
    failed += expect(!full_model.rows.empty(), "hud parameter rows");
    failed += expect(full_model.lines.back().text == L"RESET ALL OFF", "hud last line");

    vro::ControllerHudTelemetry telemetry{};
    telemetry.left.connected = true;
    telemetry.left.grip_value = 0.42f;
    telemetry.left.index_fingers_valid = true;
    telemetry.left.finger_curl = {0.1f, 0.2f, 0.3f, 0.4f, 0.5f};
    failed += expect(
        vro::FormatControllerHandHudLine(L'L', telemetry.left) == L"L GRP 42 T10 I20 M30 R40 P50",
        "left controller hud line");
    failed += expect(
        vro::FormatControllerHandHudLine(L'R', vro::ControllerHandHudSample{}) == L"R GRP --",
        "disconnected controller hud line");

    const auto telemetry_model = vro::BuildWristHudModel(
        clock, battery, controller, L"MainDesktop", 0, vro::WristHudDisplayMode::Full, true, true, telemetry);
    failed += expect(telemetry_model.lines.size() == full_model.lines.size() + 1, "telemetry adds one hud line");
    failed += expect(
        telemetry_model.lines[2].text == L"L GRP 42 T10 I20 M30 R40 P50",
        "telemetry hud line placement");

    const auto hit_visible = vro::HitTestHudParameter(full_model, 0.5f, vro::HudLineCenterV(2));
    failed += expect(hit_visible == vro::HudParameter::Visible, "visible row hit");

    const auto hit_hud = vro::HitTestHudParameter(full_model, 0.5f, vro::HudLineCenterV(6));
    failed += expect(hit_hud == vro::HudParameter::HudPanel, "hud row hit");

    const auto hit_reset = vro::HitTestHudParameter(full_model, 0.5f, vro::HudLineCenterV(7));
    failed += expect(hit_reset == vro::HudParameter::ResetPlacement, "reset row hit");

    const auto minimal_model = vro::BuildWristHudModel(
        clock, battery, controller, L"MainDesktop", 0, vro::WristHudDisplayMode::Minimal, true, true);
    failed += expect(minimal_model.lines.size() == 3, "minimal hud line count");
    failed += expect(minimal_model.text_scale == 4, "minimal model text scale");
    failed += expect(minimal_model.lines[0].text == L"12:34 SYS87%", "minimal status line");
    failed += expect(minimal_model.lines[1].text == L"VISIBLE ON", "minimal visible line");
    failed += expect(minimal_model.lines[2].text == L"SETTINGS", "minimal settings line");

    const auto hit_min_visible = vro::HitTestHudParameter(
        minimal_model, 0.5f, vro::HudLineCenterV(1, minimal_model.text_scale));
    failed += expect(hit_min_visible == vro::HudParameter::Visible, "minimal visible row hit");

    const auto hit_settings = vro::HitTestHudParameter(
        minimal_model, 0.5f, vro::HudLineCenterV(2, minimal_model.text_scale));
    failed += expect(hit_settings == vro::HudParameter::OpenSettings, "minimal settings row hit");

    vro::WristHudDisplayMode display_mode = vro::WristHudDisplayMode::Minimal;
    failed += expect(
        vro::ApplyHudParameterAtU(
            vro::HudParameter::OpenSettings,
            0.75f,
            minimal_model,
            controller,
            0,
            display_mode,
            display_mode),
        "open settings apply");
    failed += expect(display_mode == vro::WristHudDisplayMode::Full, "open settings to full");

    failed += expect(vro::IsGlyphSupported(L'M'), "glyph M supported");
    failed += expect(!vro::IsGlyphSupported(L'@'), "glyph @ unsupported");
    failed += expect(!vro::IsHudSliderParameter(vro::HudParameter::Visible), "visible is not slider");

    if (failed == 0) {
        std::printf("PASS: wrist_hud_layout\n");
    }
    return failed > 0 ? 1 : 0;
}