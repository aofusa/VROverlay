#pragma once

#include <Windows.h>

namespace vro {

struct CpuSets {
    ULONG_PTR p_core_mask = 0;
    ULONG_PTR e_core_mask = 0;
};

CpuSets DetectCpuSets() noexcept;
void PinThreadToPCores(HANDLE thread = GetCurrentThread()) noexcept;
void PinThreadToECores(HANDLE thread = GetCurrentThread()) noexcept;
void DisablePowerThrottling() noexcept;

}  // namespace vro