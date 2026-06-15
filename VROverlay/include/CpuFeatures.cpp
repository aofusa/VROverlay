#include "CpuFeatures.h"

#include <intrin.h>

namespace vro {

CpuFeatures DetectCpuFeatures() noexcept {
    int info[4]{};
    __cpuid(info, 0);
    const int max_id = info[0];

    CpuFeatures features{};
    if (max_id >= 1) {
        __cpuid(info, 1);
        features.sse42 = (info[2] & (1 << 20)) != 0;
        features.avx = (info[2] & (1 << 28)) != 0;
    }
    if (max_id >= 7) {
        __cpuidex(info, 7, 0);
        features.avx2 = (info[1] & (1 << 5)) != 0;
        features.avx512f = (info[1] & (1 << 16)) != 0;
    }
    return features;
}

bool CpuMeetsMinimumRequirements(const CpuFeatures& features) noexcept {
    return features.avx2;
}

}  // namespace vro