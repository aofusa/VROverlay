#include "CaptureEngine/CaptureRouter.h"
#include "CaptureEngine/MonitorInfo.h"
#include "Config/ConfigManager.h"
#include "Config/OverlayAttach.h"
#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"
#include "GPU/TransparencyProcessor.h"
#include "GPU/WristHUDRenderer.h"
#include "OpenVRBridge/OverlayController.h"
#include "OpenVRBridge/ControllerHandTelemetry.h"
#include "OpenVRBridge/OverlayInputHandler.h"
#include "OpenVRBridge/VROverlayManager.h"
#include "SystemMonitor/BatteryPoller.h"
#include "SystemMonitor/ClockReader.h"
#include "Input/DesktopMouseControl.h"
#include "UI/HudPointerInteraction.h"
#include "UI/OverlayPointerStamp.h"
#include "UI/SystemTray.h"
#include "UI/WristHudLayout.h"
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

struct SyncOverlayContext {
    vro::CaptureRouter& router;
    vro::VROverlayManager& vr;
    vro::AppConfig& config;
};

void LogOverlayConfig(const vro::AppConfig& config) {
    vro::log::Info("Configured overlays: %zu", config.overlays.size());
    for (size_t i = 0; i < config.overlays.size(); ++i) {
        const auto& o = config.overlays[i];
        vro::log::InfoW(
            L"  [%zu] name=%s mode=%s attach=%s visible=%s opacity=%.2f",
            i,
            o.name.c_str(),
            o.capture_mode == vro::CaptureMode::WGC ? L"wgc" : L"dxgi",
            vro::HandAttachToString(o.hand_attach),
            o.visible ? L"yes" : L"no",
            o.opacity);
    }
    vro::log::Info(
        "Wrist HUD: enabled=%s mode=%s",
        config.wrist_hud.enabled ? "yes" : "no",
        config.wrist_hud.display_mode == vro::WristHudDisplayMode::Full ? "full" : "minimal");
}

void SyncOverlayRuntime(
    size_t index,
    vro::OverlayController& controller,
    SyncOverlayContext& ctx) {
    if (index >= controller.Count()) {
        return;
    }
    const auto& state = controller.State(index);
    ctx.router.SetOpacity(index, state.opacity);
    ctx.vr.SetOverlayOpacity(index, state.opacity);
    ctx.vr.SetOverlayVisible(index, state.visible);
    if (ctx.vr.IsAvailable()) {
        ctx.vr.UpdateTrackingTransforms(controller);
    }
}

void ProcessHudInput(
    vro::VROverlayManager& vr,
    vro::OverlayController& controller,
    vro::OverlayInputHandler& input,
    vro::HudPointerInteraction& hud_interaction,
    const vro::WristHudModel& hud_model,
    SyncOverlayContext& sync_ctx,
    vro::HudPointerVisual& hud_visual,
    bool& left_grip_was_pressed,
    bool left_pointer_valid,
    bool right_pointer_valid,
    uint32_t& desktop_interaction_owner,
    bool passive_mouse_follow) {
    auto& config = sync_ctx.config;
    const uint32_t left = vr.LeftControllerIndex();
    const uint32_t right = vr.RightControllerIndex();
    vro::ControllerInputSample left_sample{};
    const bool left_ok = input.PollController(left, left_sample);

    const bool left_grip_now =
        left_ok && vro::OverlayInputHandler::GripEngaged(left_sample.grip_value, input.LeftGripEngaged());
    const bool skip_left_grab_begin =
        config.wrist_hud.enabled &&
        config.wrist_hud.display_mode == vro::WristHudDisplayMode::Minimal &&
        left_grip_now && !left_grip_was_pressed;
    if (skip_left_grab_begin) {
        config.wrist_hud.display_mode = vro::WristHudDisplayMode::Full;
        vr.SetWristHudDisplayMode(
            vro::WristHudDisplayMode::Full, config.wrist_hud.width_meters);
    }

    if (config.wrist_hud.enabled &&
        vr.WristHudHandle() != vr::k_ulOverlayHandleInvalid) {
        vro::HudPointerSample pointer{};
        uint32_t aim_device = vr::k_unTrackedDeviceIndexInvalid;
        static_cast<void>(input.RaycastHudPointerBest(
            vr.WristHudHandle(), left, right, pointer, aim_device));

        bool trigger_pressed = false;
        if (aim_device != vr::k_unTrackedDeviceIndexInvalid) {
            vro::ControllerInputSample aim_sample{};
            if (input.PollController(aim_device, aim_sample)) {
                trigger_pressed = aim_sample.trigger_pressed;
            }
        } else if (left_ok) {
            trigger_pressed = left_sample.trigger_pressed;
        }

        const auto result = hud_interaction.Update(
            hud_model,
            pointer,
            trigger_pressed,
            controller,
            hud_model.selected_overlay,
            config.wrist_hud.display_mode);
        if (result.overlay_dirty) {
            SyncOverlayRuntime(hud_model.selected_overlay, controller, sync_ctx);
        }
        if (result.display_mode_changed) {
            config.wrist_hud.display_mode = result.display_mode;
            vr.SetWristHudDisplayMode(
                config.wrist_hud.display_mode, config.wrist_hud.width_meters);
        }
        hud_visual = hud_interaction.Visual();
    } else {
        hud_visual = {};
    }

    const size_t overlay_index = hud_model.selected_overlay;
    if (overlay_index < controller.Count()) {
        const auto grab_update = input.UpdateDesktopGrab(
            controller,
            overlay_index,
            left,
            right,
            skip_left_grab_begin,
            left_pointer_valid,
            right_pointer_valid,
            desktop_interaction_owner,
            passive_mouse_follow);
        switch (grab_update.action) {
            case vro::DesktopGrabAction::Begin: {
                vr::HmdMatrix34_t overlay_world{};
                if (vr.TryGetOverlayWorldTransform(overlay_index, overlay_world)) {
                    controller.BeginGrab(
                        overlay_index,
                        grab_update.device_index,
                        grab_update.controller_pose,
                        overlay_world);
                    vr.ApplyGrabTransform(overlay_index, controller.State(overlay_index));
                    desktop_interaction_owner = grab_update.device_index;
                }
                break;
            }
            case vro::DesktopGrabAction::Update:
                if (grab_update.transform_dirty || grab_update.width_dirty) {
                    vr.ApplyGrabTransform(overlay_index, controller.State(overlay_index));
                }
                if (grab_update.width_dirty) {
                    SyncOverlayRuntime(overlay_index, controller, sync_ctx);
                }
                break;
            case vro::DesktopGrabAction::Ended:
                SyncOverlayRuntime(overlay_index, controller, sync_ctx);
                desktop_interaction_owner = vr::k_unTrackedDeviceIndexInvalid;
                break;
            case vro::DesktopGrabAction::None:
                break;
        }
    }

    left_grip_was_pressed = input.LeftGripWasEngaged();
}

void MonitorThreadProc(vro::BatteryPoller& battery) {
    vro::PinThreadToECores();
    auto tick = GetTickCount64();
    while (g_running.load()) {
        if (GetTickCount64() - tick > 5000) {
            battery.Poll();
            tick = GetTickCount64();
        }
        Sleep(250);
    }
}

void OpenVRThreadProc(
    SyncOverlayContext& sync_ctx,
    vro::ResourcePool& pool,
    vro::WristHUDRenderer& hud,
    vro::ClockReader& clock,
    vro::BatteryPoller& battery,
    vro::OverlayController& controller,
    vro::WristHudModel& hud_model) {
    auto& router = sync_ctx.router;
    auto& vr = sync_ctx.vr;
    auto& config = sync_ctx.config;
    vro::PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    vro::OverlayInputHandler input;
    vro::ControllerHandTelemetry controller_telemetry;
    vro::HudPointerInteraction hud_interaction;
    vro::DesktopMouseControl desktop_mouse;
    bool left_grip_was_pressed = false;
    vro::HudPointerVisual hud_visual;
    auto last_hud_tick = GetTickCount64();
    size_t desktop_mouse_overlay = SIZE_MAX;
    uint32_t desktop_interaction_owner = vr::k_unTrackedDeviceIndexInvalid;
    float last_left_pointer_u = 0.5f;
    float last_left_pointer_v = 0.5f;
    float last_right_pointer_u = 0.5f;
    float last_right_pointer_v = 0.5f;

    while (g_running.load()) {
        if (vr.IsAvailable()) {
            vr.UpdateTrackingTransforms(controller);

            const auto tick = GetTickCount64();
            if (config.wrist_hud.enabled && tick - last_hud_tick >= 33) {
                last_hud_tick = tick;
                controller_telemetry.TryInitializeFromExeDirectory();
                controller_telemetry.Update();
                const auto now = clock.Poll();
                battery.PollVrDevices();
                const auto bat = battery.CachedSnapshot();
                const size_t overlay_index = hud_model.selected_overlay < controller.Count()
                    ? hud_model.selected_overlay
                    : 0;
                const std::wstring overlay_name =
                    overlay_index < config.overlays.size()
                        ? config.overlays[overlay_index].name
                        : L"MainDesktop";
                const auto controller_hud_telemetry = controller_telemetry.Poll(
                    vr.LeftControllerIndex(),
                    vr.RightControllerIndex(),
                    input);
                hud_model = vro::BuildWristHudModel(
                    now,
                    bat,
                    controller,
                    overlay_name,
                    overlay_index,
                    config.wrist_hud.display_mode,
                    config.wrist_hud.show_battery,
                    config.wrist_hud.show_time,
                    controller_hud_telemetry);
            }

            vro::HudPointerSample left_desktop_pointer{};
            vro::HudPointerSample right_desktop_pointer{};
            bool left_desktop_pointer_valid = false;
            bool right_desktop_pointer_valid = false;
            const size_t desktop_index = hud_model.selected_overlay;
            const uint32_t left_controller = vr.LeftControllerIndex();
            const uint32_t right_controller = vr.RightControllerIndex();
            if (desktop_index < controller.Count()) {
                const auto& desktop_state = controller.State(desktop_index);
                if (desktop_state.visible) {
                    const float desktop_aspect =
                        pool.Width() / static_cast<float>(pool.Height());
                    const auto overlay_handle = vr.OverlayHandle(desktop_index);
                    left_desktop_pointer_valid = input.RaycastOverlayPointer(
                        overlay_handle,
                        desktop_aspect,
                        left_controller,
                        left_desktop_pointer);
                    right_desktop_pointer_valid = input.RaycastOverlayPointer(
                        overlay_handle,
                        desktop_aspect,
                        right_controller,
                        right_desktop_pointer);
                }
            }

            bool passive_mouse_follow = false;
            if (desktop_mouse.IsTracking()) {
                if (desktop_interaction_owner == vr::k_unTrackedDeviceIndexInvalid) {
                    passive_mouse_follow = true;
                } else {
                    vro::ControllerInputSample owner_sample{};
                    passive_mouse_follow =
                        input.PollController(desktop_interaction_owner, owner_sample) &&
                        !owner_sample.trigger_pressed;
                }
            }

            ProcessHudInput(
                vr,
                controller,
                input,
                hud_interaction,
                hud_model,
                sync_ctx,
                hud_visual,
                left_grip_was_pressed,
                left_desktop_pointer_valid,
                right_desktop_pointer_valid,
                desktop_interaction_owner,
                passive_mouse_follow);

            if (desktop_index < controller.Count()) {

                if (desktop_index != desktop_mouse_overlay) {
                    desktop_mouse_overlay = desktop_index;
                    vro::MonitorDesktopRect monitor_rect{};
                    if (desktop_index < config.overlays.size() &&
                        vro::QueryMonitorDesktopRect(
                            config.overlays[desktop_index].monitor_index,
                            monitor_rect)) {
                        desktop_mouse.SetMonitorRect(monitor_rect);
                    }
                }

                auto& pointer_stamp = vro::GlobalOverlayPointerStampState();
                pointer_stamp.Set(
                    desktop_index,
                    vro::OverlayPointerSlot::Left,
                    left_desktop_pointer_valid,
                    left_desktop_pointer.u,
                    left_desktop_pointer.v);
                pointer_stamp.Set(
                    desktop_index,
                    vro::OverlayPointerSlot::Right,
                    right_desktop_pointer_valid,
                    right_desktop_pointer.u,
                    right_desktop_pointer.v);

                if (left_desktop_pointer_valid) {
                    last_left_pointer_u = left_desktop_pointer.u;
                    last_left_pointer_v = left_desktop_pointer.v;
                }
                if (right_desktop_pointer_valid) {
                    last_right_pointer_u = right_desktop_pointer.u;
                    last_right_pointer_v = right_desktop_pointer.v;
                }

                const bool desktop_grabbing =
                    controller.State(desktop_index).grab_active;
                if (desktop_grabbing) {
                    desktop_mouse.ResetPointer();
                } else if (!pointer_stamp.HasAny(desktop_index)) {
                    pointer_stamp.Clear(desktop_index);
                    desktop_mouse.ResetPointer();
                    desktop_interaction_owner = vr::k_unTrackedDeviceIndexInvalid;
                } else if (!desktop_grabbing) {
                    const auto resolve_pointer_uv = [&](
                        uint32_t device,
                        bool pointer_valid,
                        float pointer_u,
                        float pointer_v,
                        float cached_u,
                        float cached_v,
                        float& out_u,
                        float& out_v) -> bool {
                        if (pointer_valid) {
                            out_u = pointer_u;
                            out_v = pointer_v;
                            return true;
                        }
                        if (desktop_interaction_owner == device && desktop_mouse.IsTracking()) {
                            out_u = cached_u;
                            out_v = cached_v;
                            return true;
                        }
                        return false;
                    };

                    const auto try_mouse_hand = [&](
                        uint32_t device,
                        bool pointer_valid,
                        float pointer_u,
                        float pointer_v,
                        float cached_u,
                        float cached_v) -> bool {
                        vro::ControllerInputSample sample{};
                        if (!input.PollController(device, sample)) {
                            return false;
                        }

                        if (desktop_interaction_owner != vr::k_unTrackedDeviceIndexInvalid &&
                            desktop_interaction_owner != device) {
                            if (!passive_mouse_follow ||
                                !sample.trigger_pressed ||
                                !pointer_valid) {
                                return false;
                            }
                            desktop_mouse.ResetPointer();
                            desktop_interaction_owner = device;
                        } else if (!vro::OverlayInputHandler::DesktopInteractionAllows(
                                       device,
                                       desktop_interaction_owner,
                                       passive_mouse_follow)) {
                            return false;
                        } else if (desktop_interaction_owner ==
                                       vr::k_unTrackedDeviceIndexInvalid &&
                                   sample.trigger_pressed &&
                                   pointer_valid) {
                            desktop_interaction_owner = device;
                        }

                        if (desktop_interaction_owner != device) {
                            return false;
                        }

                        float mouse_u = 0.0f;
                        float mouse_v = 0.0f;
                        if (!resolve_pointer_uv(
                                device,
                                pointer_valid,
                                pointer_u,
                                pointer_v,
                                cached_u,
                                cached_v,
                                mouse_u,
                                mouse_v)) {
                            return false;
                        }

                        desktop_mouse.UpdatePointer(mouse_u, mouse_v, sample.trigger_pressed);
                        return true;
                    };

                    const bool mouse_active = try_mouse_hand(
                        left_controller,
                        left_desktop_pointer_valid,
                        left_desktop_pointer.u,
                        left_desktop_pointer.v,
                        last_left_pointer_u,
                        last_left_pointer_v) ||
                        try_mouse_hand(
                            right_controller,
                            right_desktop_pointer_valid,
                            right_desktop_pointer.u,
                            right_desktop_pointer.v,
                            last_right_pointer_u,
                            last_right_pointer_v);

                    if (!mouse_active && !desktop_mouse.IsTracking()) {
                        desktop_mouse.ResetPointer();
                        desktop_interaction_owner = vr::k_unTrackedDeviceIndexInvalid;
                    }
                }
            }

            if (config.wrist_hud.enabled && !hud_model.lines.empty()) {
                Microsoft::WRL::ComPtr<ID3D12Resource> tex;
                if (hud.UpdateTexture(hud_model, hud_visual, tex) && tex) {
                    vr.UpdateWristHudTexture(tex.Get());
                }
            }

            vro::RenderedOverlayFrame latest{};
            bool got_frame = false;
            vro::RenderedOverlayFrame frame{};
            while (router.PopRenderedFrame(frame)) {
                if (got_frame) {
                    pool.ReleaseSlot(latest.processed.slot);
                }
                latest = std::move(frame);
                got_frame = true;
            }
            if (got_frame) {
                const size_t idx = latest.overlay_index;
                if (idx < controller.Count()) {
                    const float opacity = controller.State(idx).opacity;
                    latest.opacity = opacity;
                }
                if (pool.WaitForSlotPresentReady(latest.processed.slot, &g_running)) {
                    if (idx < controller.Count() && controller.State(idx).visible) {
                        ID3D12Resource* present = latest.processed.present
                            ? latest.processed.present.Get()
                            : latest.processed.texture.Get();
                        vr.SetOverlayTexture(idx, present, latest.opacity);
                    }
                }
                pool.ReleaseSlot(latest.processed.slot);
            }
        } else {
            vro::RenderedOverlayFrame frame{};
            while (router.PopRenderedFrame(frame)) {
                pool.ReleaseSlot(frame.processed.slot);
            }
        }
        if (!g_running.load()) {
            break;
        }
        Sleep(0);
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
    vro::log::Info("Using default configuration (settings are not persisted)");
    auto& config = config_mgr.Mutable();
    LogOverlayConfig(config);

    vro::log::Info("Initializing D3D12...");
    vro::D3D12Device device;
    if (!device.Initialize()) {
        LogFatalAndExit(L"D3D12 initialization failed.", 1);
    }
    LogAdapterInfo(device);
    vro::log::Info("D3D12 initialized");

    const uint32_t pool_width = vro::ChoosePoolWidth(config.overlays.data(), config.overlays.size());
    const uint32_t pool_height = vro::ChoosePoolHeight(config.overlays.data(), config.overlays.size());
    vro::log::Info("Initializing resource pool (%ux%u)...", pool_width, pool_height);
    vro::ResourcePool pool(device);
    if (!pool.Initialize(pool_width, pool_height)) {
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

    vro::OverlayController overlay_controller;
    overlay_controller.Configure(config.overlays);
    vro::WristHudModel hud_model;

    vro::VROverlayManager vr(device);
    SyncOverlayContext sync_ctx{router, vr, config};
    const bool vr_ok = vr.Initialize();
    if (vr_ok) {
        vr.CreateOverlays(config.overlays);
        vr.CreateWristHud(config.wrist_hud);
        vr.SetWristHudDisplayMode(
            config.wrist_hud.display_mode, config.wrist_hud.width_meters);
        vr.UpdateTrackingTransforms(overlay_controller);
        for (size_t i = 0; i < overlay_controller.Count(); ++i) {
            SyncOverlayRuntime(i, overlay_controller, sync_ctx);
        }
        vr.StartEventThread();
        vro::log::Info("VR overlays created");
    } else {
        vro::log::Warn("Continuing in desktop-only mode (no VR runtime)");
    }

    vro::WristHUDRenderer hud(device);
    if (!hud.Initialize(512, 256)) {
        vro::log::Warn("Wrist HUD renderer initialization failed");
    } else {
        vro::log::Info("Wrist HUD renderer initialized");
    }

    vro::ClockReader clock;
    vro::BatteryPoller battery;

    std::thread monitor_thread(MonitorThreadProc, std::ref(battery));
    std::thread openvr_thread(
        OpenVRThreadProc,
        std::ref(sync_ctx),
        std::ref(pool),
        std::ref(hud),
        std::ref(clock),
        std::ref(battery),
        std::ref(overlay_controller),
        std::ref(hud_model));
    router.Start();
    vro::log::Info("Capture router started");
    vro::log::Info("Background threads started");

    vro::SystemTray tray;
    if (!tray.Initialize(instance, L"VROverlay - VR Desktop Overlay")) {
        LogFatalAndExit(
            L"System tray initialization failed. Check notification area settings.",
            1);
    }
    vro::log::Info(
        "VROverlay ready. Aim right controller at left wrist HUD, hold trigger and slide to adjust.");
    tray.SetMenuCallback([&](UINT cmd) {
        if (cmd == vro::SystemTray::CMD_EXIT) {
            vro::log::Info("Exit requested from system tray");
            g_running = false;
        } else if (cmd == vro::SystemTray::CMD_TOGGLE_HUD) {
            if (!config.wrist_hud.enabled) {
                config.wrist_hud.enabled = true;
                if (vr_ok) {
                    vr.SetWristHudVisible(true);
                    vr.SetWristHudDisplayMode(
                        config.wrist_hud.display_mode, config.wrist_hud.width_meters);
                }
            } else {
                config.wrist_hud.display_mode =
                    config.wrist_hud.display_mode == vro::WristHudDisplayMode::Full
                        ? vro::WristHudDisplayMode::Minimal
                        : vro::WristHudDisplayMode::Full;
                if (vr_ok) {
                    vr.SetWristHudDisplayMode(
                        config.wrist_hud.display_mode, config.wrist_hud.width_meters);
                }
            }
        } else if (cmd == vro::SystemTray::CMD_TOGGLE_DESKTOP) {
            overlay_controller.ToggleVisible(0);
            if (vr_ok) {
                SyncOverlayRuntime(0, overlay_controller, sync_ctx);
            }
        } else if (cmd == vro::SystemTray::CMD_CYCLE_ATTACH) {
            overlay_controller.CycleAttachMode(0);
            if (vr_ok) {
                SyncOverlayRuntime(0, overlay_controller, sync_ctx);
            }
        } else if (cmd == vro::SystemTray::CMD_OPACITY_UP) {
            overlay_controller.AdjustOpacity(0, 0.05f);
            if (vr_ok) {
                SyncOverlayRuntime(0, overlay_controller, sync_ctx);
            }
        } else if (cmd == vro::SystemTray::CMD_OPACITY_DOWN) {
            overlay_controller.AdjustOpacity(0, -0.05f);
            if (vr_ok) {
                SyncOverlayRuntime(0, overlay_controller, sync_ctx);
            }
        }
    });

    while (g_running.load()) {
        if (!tray.ProcessMessages()) {
            break;
        }
        Sleep(1);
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