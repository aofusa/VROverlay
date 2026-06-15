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
#include "include/AppMain.h"
#include "include/ConsoleLog.h"
#include "include/SimdDispatch.h"
#include "include/ThreadAffinity.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <thread>

namespace {

std::atomic<bool> g_running{true};

BOOL WINAPI ConsoleCtrlHandler(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT || ctrl_type == CTRL_CLOSE_EVENT) {
        g_running = false;
        PostQuitMessage(0);
        return TRUE;
    }
    return FALSE;
}

void LogFatalAndExit(const wchar_t* message, int code) {
    vro::log::ErrorW(L"%s", message);
    MessageBoxW(nullptr, message, L"VROverlay", MB_ICONERROR);
    vro::log::Shutdown();
    ExitProcess(static_cast<UINT>(code));
}

LONG WINAPI UnhandledExceptionLogger(EXCEPTION_POINTERS* info) {
    if (info && info->ExceptionRecord) {
        const DWORD code = info->ExceptionRecord->ExceptionCode;
        if (code == EXCEPTION_ILLEGAL_INSTRUCTION) {
            vro::log::Error(
                "Unhandled EXCEPTION_ILLEGAL_INSTRUCTION at 0x%p",
                info->ExceptionRecord->ExceptionAddress);
            vro::log::Error(
                "This CPU or OS may lack required AVX-512 instruction support.");
        } else {
            vro::log::Error("Unhandled exception 0x%08lX at 0x%p", code, info->ExceptionRecord->ExceptionAddress);
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void LogStartupBanner() {
    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    vro::log::InfoW(L"Executable: %s", exe_path);

    wchar_t cwd[MAX_PATH]{};
    GetCurrentDirectoryW(MAX_PATH, cwd);
    vro::log::InfoW(L"Working directory: %s", cwd);
}

void LogAdapterInfo(const vro::D3D12Device& device) {
    const auto desc = device.AdapterDesc();
    vro::log::InfoW(
        L"GPU adapter: %s (vendor=0x%04X device=0x%04X dedicated=%llu MB shared=%llu MB)",
        desc.Description,
        desc.VendorId,
        desc.DeviceId,
        desc.DedicatedVideoMemory / (1024ull * 1024ull),
        desc.SharedSystemMemory / (1024ull * 1024ull));
}

void LogOverlayConfig(const vro::AppConfig& config) {
    vro::log::Info("Configured overlays: %zu", config.overlays.size());
    for (size_t i = 0; i < config.overlays.size(); ++i) {
        const auto& o = config.overlays[i];
        vro::log::InfoW(
            L"  [%zu] name=%s mode=%s opacity=%.2f",
            i,
            o.name.c_str(),
            o.capture_mode == vro::CaptureMode::WGC ? L"wgc" : L"dxgi",
            o.opacity);
    }
    vro::log::Info(
        "Wrist HUD: enabled=%s flip_to_show=%s debug_always_show=%s",
        config.wrist_hud.enabled ? "yes" : "no",
        config.wrist_hud.flip_to_show ? "yes" : "no",
        config.general.debug_always_show_hand_overlays ? "yes" : "no");
}

void MonitorThreadProc(
    vro::ClockReader& clock,
    vro::BatteryPoller& battery,
    vro::WristHUDRenderer& hud,
    vro::VROverlayManager& vr,
    vro::AppConfig& config) {
    vro::PinThreadToECores();
    auto last_second = UINT32_MAX;
    auto tick = GetTickCount64();

    while (g_running.load()) {
        const auto now = clock.Poll();
        if (now.second != last_second) {
            last_second = now.second;
            if (!config.wrist_hud.enabled) {
                Sleep(100);
                continue;
            }
            std::vector<vro::HudTextLine> lines;
            if (config.wrist_hud.show_time) {
                lines.push_back({now.time_hhmm});
            }
            if (config.wrist_hud.show_battery) {
                const auto bat = battery.Poll();
                if (bat.present) {
                    wchar_t pct[8]{};
                    vro::simd::FormatUIntPercent(static_cast<uint32_t>(bat.percent), pct);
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
            vr.UpdateTrackingTransforms();
            vro::RenderedOverlayFrame frame{};
            while (router.PopRenderedFrame(frame)) {
                vr.SetOverlayTexture(
                    frame.overlay_index,
                    frame.processed.texture.Get(),
                    frame.opacity);
                pool.ReleaseSlot(frame.processed.slot);
            }
            const bool wrist_visible = config.wrist_hud.enabled &&
                (config.general.debug_always_show_hand_overlays ||
                 !config.wrist_hud.flip_to_show || input.WristFlipped());
            vr.SetWristHudVisible(wrist_visible);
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

namespace vro {

int RunVROverlay(HINSTANCE instance) {
    SetUnhandledExceptionFilter(UnhandledExceptionLogger);
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    vro::log::Info("VROverlay starting (SIMD tier: %s)", vro::simd::ActiveTierName());
    LogStartupBanner();

    vro::DisablePowerThrottling();
    vro::log::Info("Power throttling disabled");

    const auto cpu_sets = vro::DetectCpuSets();
    vro::log::Info("CPU affinity masks: P=0x%llX E=0x%llX", cpu_sets.p_core_mask, cpu_sets.e_core_mask);

    vro::ConfigManager config_mgr;
    config_mgr.SetDefaults();
    auto& config = config_mgr.Mutable();
    vro::log::Info("Runtime configuration loaded (in-memory defaults)");
    LogOverlayConfig(config);

    vro::log::Info("Initializing D3D12...");
    vro::D3D12Device device;
    if (!device.Initialize()) {
        LogFatalAndExit(L"D3D12 initialization failed.", 1);
    }
    LogAdapterInfo(device);
    vro::log::Info("D3D12 initialized");

    vro::log::Info("Initializing resource pool (1920x1080)...");
    vro::ResourcePool pool(device);
    if (!pool.Initialize(1920, 1080)) {
        LogFatalAndExit(L"Resource pool initialization failed.", 1);
    }
    vro::log::Info("Resource pool initialized");

    vro::log::Info("Initializing embedded transparency shader...");
    vro::TransparencyProcessor alpha_processor(device);
    if (!alpha_processor.Initialize()) {
        LogFatalAndExit(L"Embedded shader initialization failed.", 1);
    }
    vro::log::Info("Transparency processor initialized");

    vro::CaptureRouter router(device, pool, alpha_processor);
    router.Configure(config.overlays);
    router.Start();
    vro::log::Info("Capture router started");

    vro::VROverlayManager vr(device);
    const bool vr_ok = vr.Initialize();
    if (vr_ok) {
        vr.CreateOverlays(config.overlays);
        vr.CreateWristHud(config.wrist_hud);
        vr.StartEventThread();
        vro::log::Info("VR overlays created");
    } else {
        vro::log::Warn("Continuing in desktop-only mode (no VR runtime)");
    }

    vro::VRInputMonitor input;
    if (vr_ok) {
        input.Initialize();
        vro::log::Info("VR input monitor initialized");
    }

    vro::WristHUDRenderer hud(device);
    if (!hud.Initialize(512, 256)) {
        vro::log::Warn("Wrist HUD renderer initialization failed");
    } else {
        vro::log::Info("Wrist HUD renderer initialized");
    }

    vro::ClockReader clock;
    vro::BatteryPoller battery;

    std::thread monitor_thread(
        MonitorThreadProc, std::ref(clock), std::ref(battery), std::ref(hud),
        std::ref(vr), std::ref(config));
    std::thread openvr_thread(
        OpenVRThreadProc, std::ref(router), std::ref(vr), std::ref(input),
        std::ref(pool), std::ref(config));
    vro::log::Info("Background threads started");

    vro::SystemTray tray;
    if (!tray.Initialize(instance, L"VROverlay - VR Desktop Overlay")) {
        LogFatalAndExit(
            L"System tray initialization failed. Check notification area settings.",
            1);
    }
    vro::log::Info("VROverlay ready. Right-click tray icon for menu, or press Ctrl+C to exit.");
    tray.SetMenuCallback([&](UINT cmd) {
        if (cmd == vro::SystemTray::CMD_EXIT) {
            g_running = false;
            PostQuitMessage(0);
        } else if (cmd == vro::SystemTray::CMD_TOGGLE_HUD) {
            config.wrist_hud.enabled = !config.wrist_hud.enabled;
            if (vr_ok) {
                vr.SetWristHudVisible(config.wrist_hud.enabled);
            }
        } else if (cmd == vro::SystemTray::CMD_OPACITY_UP) {
            for (size_t i = 0; i < config.overlays.size(); ++i) {
                const float a = (std::min)(1.0f, config.overlays[i].opacity + 0.05f);
                config.overlays[i].opacity = a;
                router.SetOpacity(i, a);
                if (vr_ok) {
                    vr.SetOverlayOpacity(i, a);
                }
            }
        } else if (cmd == vro::SystemTray::CMD_OPACITY_DOWN) {
            for (size_t i = 0; i < config.overlays.size(); ++i) {
                const float a = (std::max)(0.0f, config.overlays[i].opacity - 0.05f);
                config.overlays[i].opacity = a;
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
    vro::log::Info("VROverlay shutdown complete");
    vro::log::Shutdown();
    return 0;
}

}  // namespace vro