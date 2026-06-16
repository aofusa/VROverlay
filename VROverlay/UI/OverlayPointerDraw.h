#pragma once

#include <cstdint>

namespace vro {

void DrawPointerOnBGRA(
    uint8_t* pixels,
    uint32_t width,
    uint32_t height,
    uint32_t pitch,
    float u,
    float v) noexcept;

}  // namespace vro