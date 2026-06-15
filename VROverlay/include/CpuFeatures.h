#pragma once

namespace vro {

struct CpuFeatures {
    bool sse42 = false;
    bool avx = false;
    bool avx2 = false;
    bool avx512f = false;
};

[[nodiscard]] CpuFeatures DetectCpuFeatures() noexcept;
[[nodiscard]] bool CpuMeetsMinimumRequirements(const CpuFeatures& features) noexcept;

}  // namespace vro