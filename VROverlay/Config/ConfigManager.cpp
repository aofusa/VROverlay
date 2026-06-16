#include "Config/ConfigManager.h"
#include "Config/OverlayAttach.h"

#include <ShlObj.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace vro {
namespace {

std::wstring Trim(std::wstring_view s) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) {
        s.remove_suffix(1);
    }
    return std::wstring(s);
}

bool ParseBool(std::wstring_view v, bool& out) {
    const auto t = Trim(v);
    if (t == L"true" || t == L"1" || t == L"yes") {
        out = true;
        return true;
    }
    if (t == L"false" || t == L"0" || t == L"no") {
        out = false;
        return true;
    }
    return false;
}

bool ParseFloat(std::wstring_view v, float& out) {
    const auto t = Trim(v);
    const std::string narrow(t.begin(), t.end());
    return std::from_chars(narrow.data(), narrow.data() + narrow.size(), out).ec == std::errc{};
}

bool ParseUInt(std::wstring_view v, uint32_t& out) {
    const auto t = Trim(v);
    const std::string narrow(t.begin(), t.end());
    return std::from_chars(narrow.data(), narrow.data() + narrow.size(), out).ec == std::errc{};
}

CaptureMode ParseCaptureMode(std::wstring_view v) {
    const auto t = Trim(v);
    if (t == L"wgc") {
        return CaptureMode::WGC;
    }
    return CaptureMode::DXGI;
}

}  // namespace

bool ConfigManager::ParseIni(std::wstring_view content, AppConfig& out) {
    std::wstring current_section;
    std::unordered_map<std::wstring, std::wstring> section_kv;
    std::vector<std::pair<std::wstring, std::unordered_map<std::wstring, std::wstring>>> sections;

    auto flush_section = [&] {
        if (!current_section.empty()) {
            sections.emplace_back(current_section, section_kv);
            section_kv.clear();
        }
    };

    std::wstringstream ss;
    ss << content;
    std::wstring line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == L';' || line[0] == L'#') {
            continue;
        }
        if (line.front() == L'[' && line.back() == L']') {
            flush_section();
            current_section = line.substr(1, line.size() - 2);
            continue;
        }
        const auto eq = line.find(L'=');
        if (eq == std::wstring::npos) {
            continue;
        }
        section_kv[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
    }
    flush_section();

    out = AppConfig{};
    for (const auto& [name, kv] : sections) {
        if (name == L"general") {
            if (auto it = kv.find(L"launch_minimized"); it != kv.end()) {
                ParseBool(it->second, out.general.launch_minimized);
            }
            if (auto it = kv.find(L"start_with_steamvr"); it != kv.end()) {
                ParseBool(it->second, out.general.start_with_steamvr);
            }
        } else if (name == L"wrist_hud") {
            if (auto it = kv.find(L"enabled"); it != kv.end()) {
                bool enabled = true;
                if (ParseBool(it->second, enabled)) {
                    out.wrist_hud.enabled = enabled;
                    if (!enabled) {
                        out.wrist_hud.display_mode = WristHudDisplayMode::Minimal;
                    }
                }
            }
            if (auto it = kv.find(L"display_mode"); it != kv.end()) {
                if (it->second == L"full") {
                    out.wrist_hud.display_mode = WristHudDisplayMode::Full;
                } else if (it->second == L"minimal") {
                    out.wrist_hud.display_mode = WristHudDisplayMode::Minimal;
                }
            }
            if (auto it = kv.find(L"width_meters"); it != kv.end()) {
                ParseFloat(it->second, out.wrist_hud.width_meters);
            }
            if (auto it = kv.find(L"show_battery"); it != kv.end()) {
                ParseBool(it->second, out.wrist_hud.show_battery);
            }
            if (auto it = kv.find(L"show_time"); it != kv.end()) {
                ParseBool(it->second, out.wrist_hud.show_time);
            }
            if (auto it = kv.find(L"show_overlay_list"); it != kv.end()) {
                ParseBool(it->second, out.wrist_hud.show_overlay_list);
            }
        } else if (name.starts_with(L"overlay.")) {
            OverlayConfig oc;
            if (auto it = kv.find(L"name"); it != kv.end()) {
                oc.name = it->second;
            }
            if (auto it = kv.find(L"capture_mode"); it != kv.end()) {
                oc.capture_mode = ParseCaptureMode(it->second);
            }
            if (auto it = kv.find(L"monitor_index"); it != kv.end()) {
                ParseUInt(it->second, oc.monitor_index);
            }
            if (auto it = kv.find(L"window_title"); it != kv.end()) {
                oc.window_title = it->second;
            }
            if (auto it = kv.find(L"width_meters"); it != kv.end()) {
                ParseFloat(it->second, oc.width_meters);
            }
            if (auto it = kv.find(L"opacity"); it != kv.end()) {
                ParseFloat(it->second, oc.opacity);
            }
            if (auto it = kv.find(L"pos_x"); it != kv.end()) {
                ParseFloat(it->second, oc.pos_x);
            }
            if (auto it = kv.find(L"pos_y"); it != kv.end()) {
                ParseFloat(it->second, oc.pos_y);
            }
            if (auto it = kv.find(L"pos_z"); it != kv.end()) {
                ParseFloat(it->second, oc.pos_z);
            }
            if (auto it = kv.find(L"hand_attach"); it != kv.end()) {
                HandAttachMode attach = HandAttachMode::None;
                if (ParseHandAttach(it->second, attach)) {
                    oc.hand_attach = attach;
                }
            }
            if (auto it = kv.find(L"visible"); it != kv.end()) {
                ParseBool(it->second, oc.visible);
            }
            if (auto it = kv.find(L"place_x"); it != kv.end()) {
                ParseFloat(it->second, oc.place_x);
                oc.has_custom_placement = true;
            }
            if (auto it = kv.find(L"place_y"); it != kv.end()) {
                ParseFloat(it->second, oc.place_y);
                oc.has_custom_placement = true;
            }
            if (auto it = kv.find(L"place_z"); it != kv.end()) {
                ParseFloat(it->second, oc.place_z);
                oc.has_custom_placement = true;
            }
            if (auto it = kv.find(L"has_custom_attach_transform"); it != kv.end()) {
                ParseBool(it->second, oc.has_custom_attach_transform);
            }
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 4; ++col) {
                    wchar_t key[32]{};
                    swprintf_s(key, L"attach_%d%d", row, col);
                    if (auto it = kv.find(key); it != kv.end()) {
                        ParseFloat(it->second, oc.attach_transform[row][col]);
                        oc.has_custom_attach_transform = true;
                    }
                }
            }
            out.overlays.push_back(std::move(oc));
        }
    }

    if (out.overlays.empty()) {
        OverlayConfig def;
        def.name = L"MainDesktop";
        def.opacity = 0.85f;
        out.overlays.push_back(def);
    }
    return true;
}

AppConfig ConfigManager::CreateDefault() noexcept {
    AppConfig cfg;
    cfg.general.launch_minimized = true;
    cfg.general.start_with_steamvr = true;
    cfg.wrist_hud.enabled = true;
    cfg.wrist_hud.display_mode = WristHudDisplayMode::Minimal;
    cfg.wrist_hud.width_meters = 0.18f;
    cfg.wrist_hud.show_battery = true;
    cfg.wrist_hud.show_time = true;
    cfg.wrist_hud.show_overlay_list = true;

    OverlayConfig desktop;
    desktop.name = L"MainDesktop";
    desktop.capture_mode = CaptureMode::DXGI;
    desktop.monitor_index = 0;
    desktop.width_meters = 0.20f;
    desktop.opacity = 0.85f;
    desktop.pos_x = 0.0f;
    desktop.pos_y = 0.0f;
    desktop.pos_z = 0.0f;
    desktop.hand_attach = HandAttachMode::RightPalm;
    desktop.visible = true;
    cfg.overlays.push_back(desktop);

    return cfg;
}

std::wstring ConfigManager::ResolveUserConfigPath() noexcept {
    wchar_t appdata[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appdata))) {
        return L"config.ini";
    }
    return std::wstring(appdata) + L"\\VROverlay\\config.ini";
}

bool ConfigManager::EnsureUserConfigDirectory() noexcept {
    const auto config_path = ResolveUserConfigPath();
    const auto slash = config_path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return false;
    }
    const std::wstring directory = config_path.substr(0, slash);
    if (CreateDirectoryW(directory.c_str(), nullptr) != 0) {
        return true;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

bool ConfigManager::Load(std::wstring_view path) {
    std::wifstream file{std::wstring(path)};
    if (!file) {
        return false;
    }
    std::wstringstream buffer;
    buffer << file.rdbuf();
    return ParseIni(buffer.str(), config_);
}

bool ConfigManager::Save(std::wstring_view path) const {
    std::wofstream file{std::wstring(path)};
    if (!file) {
        return false;
    }
    file << L"[general]\n";
    file << L"launch_minimized = " << (config_.general.launch_minimized ? L"true" : L"false") << L"\n";
    file << L"start_with_steamvr = " << (config_.general.start_with_steamvr ? L"true" : L"false") << L"\n\n";

    file << L"[wrist_hud]\n";
    file << L"enabled = " << (config_.wrist_hud.enabled ? L"true" : L"false") << L"\n";
    file << L"display_mode = "
         << (config_.wrist_hud.display_mode == WristHudDisplayMode::Full ? L"full" : L"minimal")
         << L"\n";
    file << L"width_meters = " << config_.wrist_hud.width_meters << L"\n";
    file << L"show_battery = " << (config_.wrist_hud.show_battery ? L"true" : L"false") << L"\n";
    file << L"show_time = " << (config_.wrist_hud.show_time ? L"true" : L"false") << L"\n";
    file << L"show_overlay_list = " << (config_.wrist_hud.show_overlay_list ? L"true" : L"false") << L"\n\n";

    for (size_t i = 0; i < config_.overlays.size(); ++i) {
        const auto& o = config_.overlays[i];
        file << L"[overlay." << i << L"]\n";
        file << L"name = " << o.name << L"\n";
        file << L"capture_mode = " << (o.capture_mode == CaptureMode::WGC ? L"wgc" : L"dxgi") << L"\n";
        file << L"monitor_index = " << o.monitor_index << L"\n";
        if (!o.window_title.empty()) {
            file << L"window_title = " << o.window_title << L"\n";
        }
        file << L"width_meters = " << o.width_meters << L"\n";
        file << L"opacity = " << o.opacity << L"\n";
        file << L"pos_x = " << o.pos_x << L"\n";
        file << L"pos_y = " << o.pos_y << L"\n";
        file << L"pos_z = " << o.pos_z << L"\n";
        file << L"hand_attach = " << HandAttachToString(o.hand_attach) << L"\n";
        file << L"visible = " << (o.visible ? L"true" : L"false") << L"\n";
        if (o.has_custom_placement) {
            file << L"place_x = " << o.place_x << L"\n";
            file << L"place_y = " << o.place_y << L"\n";
            file << L"place_z = " << o.place_z << L"\n";
        }
        if (o.has_custom_attach_transform) {
            file << L"has_custom_attach_transform = true\n";
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 4; ++col) {
                    file << L"attach_" << row << col << L" = " << o.attach_transform[row][col]
                         << L"\n";
                }
            }
        }
        file << L"\n";
    }
    return true;
}

}  // namespace vro