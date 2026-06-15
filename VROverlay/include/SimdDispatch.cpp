#include "SimdDispatch.h"

#include "ConsoleLog.h"

namespace vro::simd {
namespace {

Tier g_tier = Tier::AVX2;
FormatTimeFn g_format_time = nullptr;
FormatPercentFn g_format_percent = nullptr;

extern "C" void FormatTimeHHMM_AVX2(uint32_t hour, uint32_t minute, wchar_t* output);
extern "C" void FormatUIntPercent_AVX2(uint32_t value, wchar_t* output);
extern "C" void FormatTimeHHMM_AVX512(uint32_t hour, uint32_t minute, wchar_t* output);
extern "C" void FormatUIntPercent_AVX512(uint32_t value, wchar_t* output);

void EnsureInitialized() noexcept {
    if (g_format_time && g_format_percent) {
        return;
    }
    Initialize(DetectCpuFeatures());
}

}  // namespace

void Initialize(const CpuFeatures& cpu) noexcept {
    if (cpu.avx512f && cpu.os_avx512_enabled) {
        g_tier = Tier::AVX512;
        g_format_time = FormatTimeHHMM_AVX512;
        g_format_percent = FormatUIntPercent_AVX512;
        log::Info("SIMD dispatch: using AVX-512 optimized formatters");
        return;
    }

    g_tier = Tier::AVX2;
    g_format_time = FormatTimeHHMM_AVX2;
    g_format_percent = FormatUIntPercent_AVX2;
    if (!cpu.avx512f) {
        log::Warn("SIMD dispatch: AVX-512 not supported by CPU; falling back to AVX2");
    } else {
        log::Warn("SIMD dispatch: AVX-512 disabled by OS; falling back to AVX2");
    }
}

Tier ActiveTier() noexcept {
    return g_tier;
}

const char* ActiveTierName() noexcept {
    return g_tier == Tier::AVX512 ? "AVX-512" : "AVX2";
}

void FormatTimeHHMM(uint32_t hour, uint32_t minute, wchar_t* output) noexcept {
    EnsureInitialized();
    g_format_time(hour, minute, output);
}

void FormatUIntPercent(uint32_t value, wchar_t* output) noexcept {
    EnsureInitialized();
    g_format_percent(value, output);
}

}  // namespace vro::simd