#include "include/ThreadAffinity.h"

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

int test_thread_affinity() {
    int failed = 0;
    const auto sets = vro::DetectCpuSets();
    failed += expect(sets.p_core_mask != 0, "p-core mask nonzero");

    vro::PinThreadToPCores();
    vro::PinThreadToECores();
    vro::DisablePowerThrottling();

    if (failed == 0) {
        std::printf("PASS: thread_affinity\n");
    }
    return failed > 0 ? 1 : 0;
}