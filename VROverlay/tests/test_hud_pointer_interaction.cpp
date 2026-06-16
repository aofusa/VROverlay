#include "UI/HudPointerInteraction.h"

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

int test_hud_pointer_interaction() {
    int failed = 0;

    std::vector<vro::OverlayConfig> configs(1);
    configs[0].opacity = 0.5f;
    configs[0].hand_attach = vro::HandAttachMode::RightPalm;
    vro::OverlayController controller;
    controller.Configure(configs);

    vro::ClockState clock{.time_hhmm = L"12:34"};
    vro::BatterySnapshot battery{};
    const auto model = vro::BuildWristHudModel(
        clock,
        battery,
        controller,
        L"MainDesktop",
        0,
        vro::WristHudDisplayMode::Full,
        false,
        true);

    failed += expect(
        vro::HitTestHudParameter(model, 0.5f, vro::HudLineCenterV(1)) ==
            vro::HudParameter::Visible,
        "pointer hits visible row");
    failed += expect(
        vro::HitTestHudParameter(model, 0.5f, vro::HudLineCenterV(3)) ==
            vro::HudParameter::Opacity,
        "pointer hits opacity row");

    failed += expect(
        vro::AttachModeAtSliderU(0.1f) == vro::HandAttachMode::RightPalm,
        "attach slider low");
    failed += expect(
        vro::AttachModeAtSliderU(0.9f) == vro::HandAttachMode::None,
        "attach slider high");

    vro::HudPointerInteraction interaction;
    const vro::HudPointerSample pointer{
        .valid = true, .u = 0.8f, .v = vro::HudLineCenterV(3)};
    auto result = interaction.Update(
        model, pointer, true, controller, 0, vro::WristHudDisplayMode::Full);
    failed += expect(result.overlay_dirty, "dragging opacity marks dirty");
    failed += expect(controller.State(0).opacity > 0.7f, "opacity slider value");

    const auto visual = interaction.Visual();
    failed += expect(visual.pointer_valid, "visual pointer valid");
    failed += expect(visual.active == vro::HudParameter::Opacity, "opacity row active");

    if (failed == 0) {
        std::printf("PASS: hud_pointer_interaction\n");
    }
    return failed > 0 ? 1 : 0;
}