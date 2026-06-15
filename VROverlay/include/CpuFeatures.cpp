#include "CpuFeatures.h"

#include <intrin.h>

namespace vro {
namespace {

bool DetectOsAvx512Enabled() noexcept {
    int info[4]{};
    __cpuid(info, 1);
    const bool osxsave = (info[2] & (1 << 27)) != 0;
    const bool avx = (info[2] & (1 << 28)) != 0;
    if (!osxsave || !avx) {
        return false;
    }

    constexpr unsigned long long kAvx512Xcr0Mask = (1ull << 5) | (1ull << 6) | (1ull << 7);
    const unsigned long long xcr0 = _xgetbv(0);
    return (xcr0 & kAvx512Xcr0Mask) == kAvx512Xcr0Mask;
}

}  // namespace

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
    if (features.avx512f) {
        features.os_avx512_enabled = DetectOsAvx512Enabled();
    }
    return features;
}

bool CpuMeetsMinimumRequirements(const CpuFeatures& features) noexcept {
    return features.avx2;
}

bool CpuSupportsAvx512(const CpuFeatures& features) noexcept {
    return features.avx512f && features.os_avx512_enabled;
}

}  // namespace vro