#include "CaptureEngine/CaptureRouter.h"
#include "Config/ConfigManager.h"
#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"
#include "GPU/TransparencyProcessor.h"
#include "GPU/WristHUDRenderer.h"
#include "OpenVRBridge/VRInputMonitor.h"
#include "OpenVRBridge/VROverlayManager.h"
#include "SystemMonitor/BatteryPoller.h"
#include "SystemMonitor/ClockReader.h"
#include "SystemMonitor/SIMDFormatter.h"
#include "UI/SystemTray.h"
#include "include/ThreadAffinity.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <thread>

namespace {

std::atomic<bool> g_running{true};
std::wstring g_config_path;

std::wstring GetConfigPath() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::filesystem::path p(path);
    return (p.parent_path() / L"VROverlay.ini").wstring();
}

void MonitorThreadProc(
    vro::ClockReader& clock,
    vro::BatteryPoller& battery,
    vro::WristHUDRenderer& hud,
    vro::VROverlayManager& vr,
    const vro::AppConfig& config) {
    vro::PinThreadToECores();
    auto last_second = UINT32_MAX;
    auto tick = GetTickCount64();

    while (g_running.load()) {
        const auto now = clock.Poll();
        if (now.second != last_second) {
            last_second = now.second;
            std::vector<vro::HudTextLine> lines;
            if (config.wrist_hud.show_time) {
                lines.push_back({now.time_hhmm});
            }
            if (config.wrist_hud.show_battery) {
                const auto bat = battery.Poll();
                if (bat.present) {
                    wchar_t pct[8]{};
                    FormatUIntPercent_AVX512(static_cast<uint32_t>(bat.percent), pct);
                    std::wstring label = bat.charging ? L"+" : L"";
                    label += pct;
                    lines.push_back({label});
                }
            }
            if (config.wrist_hud.show_overlay_list) {
                for (size_t i = 0; i < config.overlays.size(); ++i) {
                    lines.push_back({config.overlays[i].name});
                }
            }
            Microsoft::WRL::ComPtr<ID3D12Resource> tex;
            if (hud.UpdateTexture(lines, tex) && tex) {
                vr.UpdateWristHudTexture(tex.Get());
            }
        }

        if (GetTickCount64() - tick > 5000) {
            battery.Poll();
            tick = GetTickCount64();
        }
        Sleep(100);
    }
}

void OpenVRThreadProc(
    vro::CaptureRouter& router,
    vro::VROverlayManager& vr,
    vro::VRInputMonitor& input,
    vro::ResourcePool& pool,
    const vro::AppConfig& config) {
    vro::PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    while (g_running.load()) {
        if (vr.IsAvailable()) {
            input.Update();
            vro::RenderedOverlayFrame frame{};
            while (router.PopRenderedFrame(frame)) {
                vr.SetOverlayTexture(
                    frame.overlay_index,
                    frame.processed.texture.Get(),
                    frame.opacity);
                pool.ReleaseSlot(frame.processed.slot);
            }
            if (config.wrist_hud.flip_to_show) {
                vr.SetWristHudVisible(input.WristFlipped());
            }
        } else {
            vro::RenderedOverlayFrame frame{};
            while (router.PopRenderedFrame(frame)) {
                pool.ReleaseSlot(frame.processed.slot);
            }
        }
        Sleep(1);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    vro::DisablePowerThrottling();
    vro::DetectCpuSets();

    g_config_path = GetConfigPath();
    vro::ConfigManager config_mgr;
    if (!config_mgr.Load(g_config_path)) {
        config_mgr.Mutable() = vro::AppConfig{};
        config_mgr.Save(g_config_path);
    }
    const auto& config = config_mgr.Get();

    vro::D3D12Device device;
    if (!device.Initialize()) {
        MessageBoxW(nullptr, L"D3D12 initialization failed.", L"VROverlay", MB_ICONERROR);
        return 1;
    }

    vro::ResourcePool pool(device);
    if (!pool.Initialize(1920, 1080)) {
        MessageBoxW(nullptr, L"Resource pool initialization failed.", L"VROverlay", MB_ICONERROR);
        return 1;
    }

    const auto shader_dir = std::filesystem::path(L"shaders");
    std::filesystem::path exe_dir;
    {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        exe_dir = std::filesystem::path(path).parent_path();
    }

    vro::TransparencyProcessor alpha_processor(device);
    if (!alpha_processor.Initialize(exe_dir / shader_dir)) {
        MessageBoxW(nullptr, L"Shader initialization failed.", L"VROverlay", MB_ICONERROR);
        return 1;
    }

    vro::CaptureRouter router(device, pool, alpha_processor);
    router.Configure(config.overlays);
    router.Start();

    vro::VROverlayManager vr(device);
    const bool vr_ok = vr.Initialize();
    if (vr_ok) {
        vr.CreateOverlays(config.overlays);
        vr.CreateWristHud(config.wrist_hud);
        vr.StartEventThread();
    }

    vro::VRInputMonitor input;
    if (vr_ok) {
        input.Initialize();
    }

    vro::WristHUDRenderer hud(device);
    hud.Initialize(512, 256);

    vro::ClockReader clock;
    vro::BatteryPoller battery;

    std::thread monitor_thread(
        MonitorThreadProc, std::ref(clock), std::ref(battery), std::ref(hud),
        std::ref(vr), std::ref(config));
    std::thread openvr_thread(
        OpenVRThreadProc, std::ref(router), std::ref(vr), std::ref(input),
        std::ref(pool), std::ref(config));

    vro::SystemTray tray;
    tray.Initialize(instance, L"VROverlay - VR Desktop Overlay");
    tray.SetMenuCallback([&](UINT cmd) {
        if (cmd == vro::SystemTray::CMD_EXIT) {
            g_running = false;
            PostQuitMessage(0);
        } else if (cmd == vro::SystemTray::CMD_OPACITY_UP) {
            for (size_t i = 0; i < config.overlays.size(); ++i) {
                const float a = (std::min)(1.0f, config.overlays[i].opacity + 0.05f);
                router.SetOpacity(i, a);
                if (vr_ok) {
                    vr.SetOverlayOpacity(i, a);
                }
            }
        } else if (cmd == vro::SystemTray::CMD_OPACITY_DOWN) {
            for (size_t i = 0; i < config.overlays.size(); ++i) {
                const float a = (std::max)(0.0f, config.overlays[i].opacity - 0.05f);
                router.SetOpacity(i, a);
                if (vr_ok) {
                    vr.SetOverlayOpacity(i, a);
                }
            }
        }
    });

    while (g_running.load() && tray.ProcessMessages()) {
        Sleep(16);
    }

    g_running = false;
    router.Stop();
    if (vr_ok) {
        vr.StopEventThread();
    }
    if (monitor_thread.joinable()) {
        monitor_thread.join();
    }
    if (openvr_thread.joinable()) {
        openvr_thread.join();
    }
    input.Shutdown();
    vr.Shutdown();
    alpha_processor.Shutdown();
    hud.Shutdown();
    pool.Shutdown();
    device.Shutdown();
    tray.Shutdown();
    return 0;
}