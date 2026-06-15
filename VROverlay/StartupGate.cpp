#include "include/AppMain.h"
#include "include/ConsoleLog.h"
#include "include/CpuFeatures.h"

#include <Windows.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    vro::log::Init();
    vro::log::Info("VROverlay startup gate");

    const auto cpu = vro::DetectCpuFeatures();
    vro::log::Info(
        "CPU features: SSE4.2=%s AVX=%s AVX2=%s AVX512F=%s OS_AVX512=%s",
        cpu.sse42 ? "yes" : "no",
        cpu.avx ? "yes" : "no",
        cpu.avx2 ? "yes" : "no",
        cpu.avx512f ? "yes" : "no",
        cpu.os_avx512_enabled ? "yes" : "no");

    if (!vro::CpuMeetsMinimumRequirements(cpu)) {
        if (!cpu.avx512f) {
            vro::log::Error("AVX-512 (AVX512F) is not supported by this CPU.");
        }
        if (!cpu.os_avx512_enabled) {
            vro::log::Error("AVX-512 is not enabled by the operating system (XCR0).");
        }
        vro::log::Error("VROverlay requires AVX-512 and cannot start on this system.");
        vro::log::Shutdown();
        return 2;
    }

    vro::log::Info("AVX-512 requirement satisfied; entering main initialization");
    return vro::RunVROverlay(instance);
}