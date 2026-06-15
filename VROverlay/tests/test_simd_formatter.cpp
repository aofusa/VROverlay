#include "SystemMonitor/SIMDFormatter.h"

#include <cstdio>
#include <cstring>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_simd_formatter() {
    int failed = 0;

    wchar_t time_buf[8]{};
    FormatTimeHHMM_AVX512(14, 5, time_buf);
    failed += expect(time_buf[0] == L'1' && time_buf[1] == L'4' && time_buf[2] == L':' &&
                     time_buf[3] == L'0' && time_buf[4] == L'5', "time 14:05");

    FormatTimeHHMM_AVX512(9, 3, time_buf);
    failed += expect(time_buf[0] == L'0' && time_buf[1] == L'9' && time_buf[2] == L':' &&
                     time_buf[3] == L'0' && time_buf[4] == L'3', "time 09:03");

    wchar_t pct_buf[8]{};
    FormatUIntPercent_AVX512(75, pct_buf);
    failed += expect(pct_buf[0] == L'7' && pct_buf[1] == L'5' && pct_buf[2] == L'%', "percent 75");

    FormatUIntPercent_AVX512(100, pct_buf);
    failed += expect(wcscmp(pct_buf, L"100%") == 0, "percent 100");

    if (failed == 0) {
        std::printf("PASS: simd_formatter\n");
    }
    return failed > 0 ? 1 : 0;
}