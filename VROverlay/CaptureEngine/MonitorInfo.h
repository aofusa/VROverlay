#pragma once

#include "Config/ConfigManager.h"

#include <cstddef>
#include <cstdint>

namespace vro {

[[nodiscard]] bool QueryMonitorSize(
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept;
[[nodiscard]] bool QueryDuplicationSize(
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept;

[[nodiscard]] uint32_t ChoosePoolWidth(const OverlayConfig* overlays, size_t count) noexcept;
[[nodiscard]] uint32_t ChoosePoolHeight(const OverlayConfig* overlays, size_t count) noexcept;

}  // namespace vro