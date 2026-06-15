#include "SystemMonitor/BatteryPoller.h"

#include <Windows.h>
#include <winternl.h>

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

}  // namespace

BatteryState BatteryPoller::Poll() noexcept {
    BatteryState state{};
    const auto NtPowerInfo = GetNtPowerInfo();
    if (!NtPowerInfo) {
        cached_ = state;
        return state;
    }

    SYSTEM_BATTERY_STATE sbs{};
    if (NtPowerInfo(SystemBatteryState, nullptr, 0, &sbs, sizeof(sbs)) != 0) {
        cached_ = state;
        return state;
    }

    state.present = sbs.BatteryPresent != 0;
    state.charging = sbs.Charging != 0;
    if (state.present && sbs.MaxCapacity > 0) {
        state.percent = static_cast<float>(sbs.RemainingCapacity) /
                        static_cast<float>(sbs.MaxCapacity) * 100.0f;
    }
    cached_ = state;
    return state;
}

}  // namespace vro