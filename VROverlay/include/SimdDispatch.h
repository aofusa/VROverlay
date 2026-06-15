#pragma once

#include "CpuFeatures.h"

#include <cstdint>

namespace vro::simd {

enum class Tier {
    AVX2,
    AVX512,
};

using FormatTimeFn = void (*)(uint32_t hour, uint32_t minute, wchar_t* output);
using FormatPercentFn = void (*)(uint32_t value, wchar_t* output);

void Initialize(const CpuFeatures& cpu) noexcept;
[[nodiscard]] Tier ActiveTier() noexcept;
[[nodiscard]] const char* ActiveTierName() noexcept;

void FormatTimeHHMM(uint32_t hour, uint32_t minute, wchar_t* output) noexcept;
void FormatUIntPercent(uint32_t value, wchar_t* output) noexcept;

}  // namespace vro::simd