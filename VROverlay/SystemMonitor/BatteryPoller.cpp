#include "SystemMonitor/BatteryPoller.h"

#include "OpenVRBridge/ControllerLookup.h"

#include <Windows.h>
#include <openvr.h>
#include <winternl.h>

#include <algorithm>

namespace vro {
namespace {

using NtPowerInfoFn = NTSTATUS(WINAPI*)(POWER_INFORMATION_LEVEL, PVOID, ULONG, PVOID, ULONG);

struct SYSTEM_BATTERY_STATE {
    ULONG AcOnLine;
    ULONG BatteryPresent;
    ULONG Charging;
    ULONG Discharging;
    ULONG Spare1[3];
    ULONG Tag;
    ULONG MaxCapacity;
    ULONG RemainingCapacity;
    ULONG Rate;
    ULONG EstimatedTime;
    ULONG DefaultAlert1;
    ULONG DefaultAlert2;
};

constexpr auto SystemBatteryState = static_cast<POWER_INFORMATION_LEVEL>(5);

NtPowerInfoFn GetNtPowerInfo() noexcept {
    static const auto fn = reinterpret_cast<NtPowerInfoFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "CallNtPowerInformation"));
    return fn;
}

VrBatteryReading ReadVrBattery(vr::IVRSystem* system, uint32_t index) noexcept {
    VrBatteryReading out{};
    if (!system || index == vr::k_unTrackedDeviceIndexInvalid ||
        !system->IsTrackedDeviceConnected(index)) {
        return out;
    }

    vr::ETrackedPropertyError err = vr::TrackedProp_Success;
    const float level = system->GetFloatTrackedDeviceProperty(
        index, vr::Prop_DeviceBatteryPercentage_Float, &err);
    if (err != vr::TrackedProp_Success) {
        return out;
    }

    out.present = true;
    out.percent = std::clamp(level * 100.0f, 0.0f, 100.0f);
    return out;
}

}  // namespace

BatteryState BatteryPoller::Poll() noexcept {
    BatteryState state{};
    const auto NtPowerInfo = GetNtPowerInfo();
    if (!NtPowerInfo) {
        snapshot_.system = state;
        return state;
    }

    SYSTEM_BATTERY_STATE sbs{};
    if (NtPowerInfo(SystemBatteryState, nullptr, 0, &sbs, sizeof(sbs)) != 0) {
        snapshot_.system = state;
        return state;
    }

    state.present = sbs.BatteryPresent != 0;
    state.charging = sbs.Charging != 0;
    if (state.present && sbs.MaxCapacity > 0) {
        state.percent = static_cast<float>(sbs.RemainingCapacity) /
                        static_cast<float>(sbs.MaxCapacity) * 100.0f;
    }
    snapshot_.system = state;
    return state;
}

void BatteryPoller::PollVrDevices() noexcept {
    snapshot_.hmd = {};
    snapshot_.left_controller = {};
    snapshot_.right_controller = {};

    auto* system = vr::VRSystem();
    if (!system) {
        return;
    }

    for (uint32_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i) {
        if (!system->IsTrackedDeviceConnected(i)) {
            continue;
        }
        if (system->GetTrackedDeviceClass(i) == vr::TrackedDeviceClass_HMD) {
            snapshot_.hmd = ReadVrBattery(system, i);
            break;
        }
    }

    snapshot_.left_controller = ReadVrBattery(system, vrctrl::FindLeftController());
    snapshot_.right_controller = ReadVrBattery(system, vrctrl::FindRightController());
}

}  // namespace vro