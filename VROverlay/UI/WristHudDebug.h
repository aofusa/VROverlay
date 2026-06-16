#pragma once

#include "Config/ConfigManager.h"
#include "UI/WristHudLayout.h"

#include <openvr.h>
#include <string>
#include <vector>

namespace vro {

struct WristHudAttachDebug {
    vr::HmdMatrix34_t device_to_overlay{};
    bool world_valid = false;
    vr::HmdMatrix34_t world{};
};

[[nodiscard]] std::vector<std::wstring> FormatWristHudDebugLines(
    const WristHudAttachDebug& debug,
    WristHudDisplayMode display_mode);
void AppendWristHudDebugLines(
    WristHudModel& model,
    const WristHudAttachDebug& debug,
    WristHudDisplayMode display_mode);

}  // namespace vro