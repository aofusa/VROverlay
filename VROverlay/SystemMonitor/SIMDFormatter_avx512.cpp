#include <cstdint>
#include <immintrin.h>

namespace {

void StoreWCharsAvx512(
    wchar_t* output,
    __mmask32 count,
    wchar_t c0,
    wchar_t c1,
    wchar_t c2,
    wchar_t c3,
    wchar_t c4) {
    const __m512i packed = _mm512_set_epi16(
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, c4, c3,
        c2, c1, c0);
    _mm512_mask_storeu_epi16(output, count, packed);
}

}  // namespace

extern "C" void FormatTimeHHMM_AVX512(uint32_t hour, uint32_t minute, wchar_t* output) {
    const wchar_t h1 = static_cast<wchar_t>(L'0' + (hour / 10));
    const wchar_t h2 = static_cast<wchar_t>(L'0' + (hour % 10));
    const wchar_t m1 = static_cast<wchar_t>(L'0' + (minute / 10));
    const wchar_t m2 = static_cast<wchar_t>(L'0' + (minute % 10));
    StoreWCharsAvx512(output, 0x1F, h1, h2, L':', m1, m2);
}

extern "C" void FormatUIntPercent_AVX512(uint32_t value, wchar_t* output) {
    if (value >= 100) {
        StoreWCharsAvx512(output, 0x0F, L'1', L'0', L'0', L'%', 0);
        return;
    }

    const uint32_t tens = value / 10;
    const uint32_t ones = value % 10;
    if (tens > 0) {
        const wchar_t t = static_cast<wchar_t>(L'0' + tens);
        const wchar_t o = static_cast<wchar_t>(L'0' + ones);
        StoreWCharsAvx512(output, 0x07, t, o, L'%', 0, 0);
        return;
    }

    const wchar_t o = static_cast<wchar_t>(L'0' + ones);
    StoreWCharsAvx512(output, 0x03, o, L'%', 0, 0, 0);
}