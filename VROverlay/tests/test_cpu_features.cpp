#include "include/CpuFeatures.h"

#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_cpu_features() {
    int failed = 0;
    const auto cpu = vro::DetectCpuFeatures();

    failed += expect(cpu.sse42, "sse4.2 on host cpu");
    failed += expect(cpu.avx, "avx on host cpu");
    failed += expect(cpu.avx2, "avx2 on host cpu");
    failed += expect(vro::CpuMeetsMinimumRequirements(cpu), "minimum avx2 requirements");

    if (cpu.avx512f && cpu.os_avx512_enabled) {
        failed += expect(vro::CpuSupportsAvx512(cpu), "avx512 available when advertised");
    }

    if (failed == 0) {
        std::printf("PASS: cpu_features\n");
    }
    return failed > 0 ? 1 : 0;
}