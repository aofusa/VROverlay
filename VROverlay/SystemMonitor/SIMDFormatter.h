#pragma once

#include <cstdint>

extern "C" void FormatTimeHHMM_AVX2(uint32_t hour, uint32_t minute, wchar_t* output);
extern "C" void FormatUIntPercent_AVX2(uint32_t value, wchar_t* output);
extern "C" void FormatTimeHHMM_AVX512(uint32_t hour, uint32_t minute, wchar_t* output);
extern "C" void FormatUIntPercent_AVX512(uint32_t value, wchar_t* output);