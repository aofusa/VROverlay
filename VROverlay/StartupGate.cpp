#include "include/AppMain.h"
#include "include/ConsoleLog.h"
#include "include/CpuFeatures.h"
#include "include/SimdDispatch.h"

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
        vro::log::Error("AVX2 is not supported by this CPU.");
        vro::log::Error("VROverlay requires at least AVX2 and cannot start on this system.");
        vro::log::Shutdown();
        return 2;
    }

    vro::simd::Initialize(cpu);
    vro::log::Info("SIMD tier selected: %s", vro::simd::ActiveTierName());
    return vro::RunVROverlay(instance);
}