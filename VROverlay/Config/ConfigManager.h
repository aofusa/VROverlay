#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vro {

enum class CaptureMode { DXGI, WGC };

enum class HandAttachMode {
    None,
    WorldFixed,
    LeftDorsal,
    LeftPalm,
    RightDorsal,
    RightPalm,
};

struct OverlayConfig {
    std::wstring name;
    CaptureMode capture_mode = CaptureMode::DXGI;
    uint32_t monitor_index = 0;
    std::wstring window_title;
    float width_meters = 1.5f;
    float opacity = 1.0f;
    float pos_x = 0.0f;
    float pos_y = 0.0f;
    float pos_z = -1.5f;
    HandAttachMode hand_attach = HandAttachMode::None;
    bool visible = true;
    float place_x = 0.0f;
    float place_y = 1.2f;
    float place_z = -1.5f;
    bool has_custom_placement = false;
    bool has_custom_attach_transform = false;
    float attach_transform[3][4]{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
    };
};

enum class WristHudDisplayMode { Minimal, Full };

struct WristHudConfig {
    bool enabled = true;
    WristHudDisplayMode display_mode = WristHudDisplayMode::Minimal;
    float width_meters = 0.18f;
    bool show_battery = true;
    bool show_time = true;
    bool show_overlay_list = true;
};

struct GeneralConfig {
    bool launch_minimized = true;
    bool start_with_steamvr = true;
    bool debug_always_show_hand_overlays = false;
};

struct AppConfig {
    GeneralConfig general;
    std::vector<OverlayConfig> overlays;
    WristHudConfig wrist_hud;
};

class ConfigManager {
public:
    bool Load(std::wstring_view path);
    bool Save(std::wstring_view path) const;

    [[nodiscard]] const AppConfig& Get() const noexcept { return config_; }
    AppConfig& Mutable() noexcept { return config_; }

    void SetDefaults() noexcept { config_ = CreateDefault(); }

    [[nodiscard]] static AppConfig CreateDefault() noexcept;
    [[nodiscard]] static std::wstring ResolveUserConfigPath() noexcept;
    static bool EnsureUserConfigDirectory() noexcept;
    static bool ParseIni(std::wstring_view content, AppConfig& out);

private:
    AppConfig config_;
};

}  // namespace vro