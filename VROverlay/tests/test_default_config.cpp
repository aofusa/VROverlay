#include "Config/ConfigManager.h"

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

int test_default_config() {
    int failed = 0;
    const auto cfg = vro::ConfigManager::CreateDefault();

    failed += expect(cfg.overlays.size() == 2, "default overlay count");
    failed += expect(cfg.overlays[0].name == L"MainDesktop", "default desktop name");
    failed += expect(cfg.overlays[0].opacity == 0.85f, "default desktop opacity");
    failed += expect(
        cfg.overlays[0].hand_attach == vro::HandAttachMode::RightDorsal,
        "default desktop right dorsal");
    failed += expect(
        cfg.overlays[1].hand_attach == vro::HandAttachMode::RightPalm,
        "default browser right palm");
    failed += expect(cfg.overlays[0].pos_y == 0.0f, "default desktop pos_y");
    failed += expect(cfg.overlays[1].capture_mode == vro::CaptureMode::WGC, "default wgc mode");
    failed += expect(cfg.wrist_hud.enabled, "default wrist hud enabled");
    failed += expect(!cfg.general.debug_always_show_hand_overlays, "default debug always show off");
    failed += expect(!cfg.wrist_hud.flip_to_show, "default wrist hud always visible");

    vro::ConfigManager mgr;
    mgr.SetDefaults();
    failed += expect(mgr.Get().overlays.size() == 2, "SetDefaults overlay count");

    if (failed == 0) {
        std::printf("PASS: default_config\n");
    }
    return failed > 0 ? 1 : 0;
}