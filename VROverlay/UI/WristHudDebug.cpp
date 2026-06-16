#include "UI/WristHudDebug.h"

#include <cmath>
#include <cwchar>
#include <vector>

namespace vro {
namespace {

int QuantCenti(float value) noexcept {
    return static_cast<int>(std::lround(value * 100.0f));
}

std::wstring FormatVec3Line(const wchar_t* label, float x, float y, float z) {
    wchar_t line[28]{};
    std::swprintf(
        line,
        28,
        L"%s %+03d %+03d %+03d",
        label,
        QuantCenti(x),
        QuantCenti(y),
        QuantCenti(z));
    return line;
}

void ExtractBasis(
    const vr::HmdMatrix34_t& matrix,
    float& x0,
    float& y0,
    float& z0,
    float& x1,
    float& y1,
    float& z1,
    float& x2,
    float& y2,
    float& z2) noexcept {
    x0 = matrix.m[0][0];
    y0 = matrix.m[1][0];
    z0 = matrix.m[2][0];
    x1 = matrix.m[0][1];
    y1 = matrix.m[1][1];
    z1 = matrix.m[2][1];
    x2 = matrix.m[0][2];
    y2 = matrix.m[1][2];
    z2 = matrix.m[2][2];
}

void ExtractEulerDeg(
    const vr::HmdMatrix34_t& matrix,
    float& pitch,
    float& yaw,
    float& roll) noexcept {
    const float sy = std::sqrt(matrix.m[0][0] * matrix.m[0][0] + matrix.m[1][0] * matrix.m[1][0]);
    constexpr float kRadToDeg = 57.2957795f;
    if (sy >= 1e-4f) {
        pitch = std::atan2(matrix.m[2][0], matrix.m[2][2]) * kRadToDeg;
        yaw = std::atan2(-matrix.m[0][2], sy) * kRadToDeg;
        roll = std::atan2(matrix.m[1][0], matrix.m[0][0]) * kRadToDeg;
        return;
    }
    pitch = std::atan2(-matrix.m[2][1], matrix.m[1][1]) * kRadToDeg;
    yaw = std::atan2(-matrix.m[0][2], sy) * kRadToDeg;
    roll = 0.0f;
}

}  // namespace

std::vector<std::wstring> FormatWristHudDebugLines(
    const WristHudAttachDebug& debug,
    WristHudDisplayMode display_mode) {
    std::vector<std::wstring> lines;
    const auto& attach = debug.device_to_overlay;
    lines.push_back(FormatVec3Line(
        L"OFS",
        attach.m[0][3],
        attach.m[1][3],
        attach.m[2][3]));

    float x0 = 0.0f;
    float y0 = 0.0f;
    float z0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float z1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;
    float z2 = 0.0f;
    ExtractBasis(attach, x0, y0, z0, x1, y1, z1, x2, y2, z2);
    lines.push_back(FormatVec3Line(L"XAX", x0, y0, z0));
    lines.push_back(FormatVec3Line(L"YAX", x1, y1, z1));
    lines.push_back(FormatVec3Line(L"ZAX", x2, y2, z2));

    if (display_mode == WristHudDisplayMode::Minimal) {
        return lines;
    }

    float pitch = 0.0f;
    float yaw = 0.0f;
    float roll = 0.0f;
    ExtractEulerDeg(attach, pitch, yaw, roll);
    lines.push_back(FormatVec3Line(L"REL", pitch, yaw, roll));

    if (debug.world_valid) {
        ExtractEulerDeg(debug.world, pitch, yaw, roll);
        lines.push_back(FormatVec3Line(L"WLD", pitch, yaw, roll));
    } else {
        lines.push_back(L"WLD --- --- ---");
    }

    return lines;
}

void AppendWristHudDebugLines(
    WristHudModel& model,
    const WristHudAttachDebug& debug,
    WristHudDisplayMode display_mode) {
    for (const auto& line : FormatWristHudDebugLines(debug, display_mode)) {
        model.lines.push_back({line});
    }
}

}  // namespace vro