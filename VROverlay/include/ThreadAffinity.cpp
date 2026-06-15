#include "ThreadAffinity.h"

#include <vector>

namespace vro {

namespace {

CpuSets g_cpu_sets{};

}  // namespace

CpuSets DetectCpuSets() noexcept {
    if (g_cpu_sets.p_core_mask != 0 || g_cpu_sets.e_core_mask != 0) {
        return g_cpu_sets;
    }

    DWORD bufsize = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bufsize);
    if (bufsize == 0) {
        g_cpu_sets.p_core_mask = (1ull << GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) - 1;
        return g_cpu_sets;
    }

    std::vector<BYTE> buf(bufsize);
    if (!GetLogicalProcessorInformationEx(
            RelationProcessorCore,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()),
            &bufsize)) {
        g_cpu_sets.p_core_mask = (1ull << GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) - 1;
        return g_cpu_sets;
    }

    auto* info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data());
    BYTE* end = buf.data() + bufsize;
    while (reinterpret_cast<BYTE*>(info) < end) {
        if (info->Relationship == RelationProcessorCore) {
            const ULONG_PTR mask = info->Processor.GroupMask[0].Mask;
            if (info->Processor.EfficiencyClass == 0) {
                g_cpu_sets.p_core_mask |= mask;
            } else {
                g_cpu_sets.e_core_mask |= mask;
            }
        }
        info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(
            reinterpret_cast<BYTE*>(info) + info->Size);
    }

    if (g_cpu_sets.p_core_mask == 0) {
        g_cpu_sets.p_core_mask = (1ull << GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) - 1;
    }
    return g_cpu_sets;
}

void PinThreadToPCores(HANDLE thread) noexcept {
    const auto sets = DetectCpuSets();
    if (sets.p_core_mask != 0) {
        SetThreadAffinityMask(thread, sets.p_core_mask);
    }
}

void PinThreadToECores(HANDLE thread) noexcept {
    const auto sets = DetectCpuSets();
    const ULONG_PTR mask = sets.e_core_mask != 0 ? sets.e_core_mask : sets.p_core_mask;
    if (mask != 0) {
        SetThreadAffinityMask(thread, mask);
    }
}

void DisablePowerThrottling() noexcept {
    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    state.StateMask = 0;
    SetProcessInformation(
        GetCurrentProcess(),
        ProcessPowerThrottling,
        &state,
        sizeof(state));
}

}  // namespace vro