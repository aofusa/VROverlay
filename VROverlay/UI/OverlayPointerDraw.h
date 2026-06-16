#pragma once

#include <cstdint>

namespace vro {

void DrawPointerOnBGRA(
    uint8_t* pixels,
    uint32_t width,
    uint32_t height,
    uint32_t pitch,
    float u,
    float v,
    uint8_t ring_b = 0,
    uint8_t ring_g = 204,
    uint8_t ring_r = 255) noexcept;

}  // namespace vro