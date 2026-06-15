#include "GPU/D3D12Device.h"
#include "GPU/TransparencyProcessor.h"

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

int test_transparency_processor() {
    int failed = 0;

    vro::D3D12Device device;
    failed += expect(device.Initialize(), "D3D12 device init");

    vro::TransparencyProcessor processor(device);
    failed += expect(processor.Initialize(), "TransparencyProcessor init with embedded CSO");

    processor.Shutdown();
    device.Shutdown();

    if (failed == 0) {
        std::printf("PASS: transparency_processor\n");
    }
    return failed > 0 ? 1 : 0;
}