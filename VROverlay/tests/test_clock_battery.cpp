#include "SystemMonitor/BatteryPoller.h"
#include "SystemMonitor/ClockReader.h"
#include "include/CpuFeatures.h"
#include "include/SimdDispatch.h"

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

int test_clock_battery() {
    int failed = 0;
    vro::simd::Initialize(vro::DetectCpuFeatures());

    vro::ClockReader clock;
    const auto t = clock.Poll();
    failed += expect(t.hour < 24, "hour range");
    failed += expect(t.minute < 60, "minute range");
    failed += expect(t.time_hhmm.size() == 5, "hh:mm length");
    failed += expect(t.time_hhmm[2] == L':', "colon");

    vro::BatteryPoller battery;
    const auto b = battery.Poll();
    failed += expect(b.percent >= 0.0f && b.percent <= 100.0f, "battery percent range");

    if (failed == 0) {
        std::printf("PASS: clock_battery\n");
    }
    return failed > 0 ? 1 : 0;
}