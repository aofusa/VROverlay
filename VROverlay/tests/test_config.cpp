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

int test_config() {
    int failed = 0;
    const std::wstring ini = LR"(
[general]
launch_minimized = true
start_with_steamvr = true

[wrist_hud]
enabled = true
width_meters = 0.18
show_battery = true
show_time = true
show_overlay_list = true
flip_to_show = true

[overlay.0]
name = MainDesktop
monitor_index = 0
width_meters = 1.5
opacity = 0.85
pos_x = 0.0
pos_y = 1.5
pos_z = -1.5

[overlay.1]
name = BrowserWindow
capture_mode = wgc
window_title = Firefox
width_meters = 1.2
opacity = 0.90
)";

    vro::AppConfig cfg;
    failed += expect(vro::ConfigManager::ParseIni(ini, cfg), "parse ini");
    failed += expect(cfg.overlays.size() == 2, "overlay count");
    failed += expect(cfg.overlays[0].name == L"MainDesktop", "overlay0 name");
    failed += expect(cfg.overlays[0].opacity == 0.85f, "overlay0 opacity");
    failed += expect(cfg.overlays[1].capture_mode == vro::CaptureMode::WGC, "overlay1 wgc");
    failed += expect(cfg.wrist_hud.show_time, "wrist time");

    if (failed == 0) {
        std::printf("PASS: config\n");
    }
    return failed > 0 ? 1 : 0;
}