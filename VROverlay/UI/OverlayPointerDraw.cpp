#include "UI/OverlayPointerDraw.h"

#include <algorithm>
#include <cmath>

namespace vro {
namespace {

void PutPixel(uint8_t* pixels, uint32_t pitch, uint32_t x, uint32_t y, uint8_t b, uint8_t g, uint8_t r, uint8_t a) noexcept {
    uint8_t* dst = pixels + y * pitch + x * 4;
    const float src_a = static_cast<float>(a) / 255.0f;
    const float dst_a = static_cast<float>(dst[3]) / 255.0f;
    const float out_a = src_a + dst_a * (1.0f - src_a);
    if (out_a <= 1e-4f) {
        return;
    }
    const auto blend = [&](uint8_t src_c, uint8_t dst_c) -> uint8_t {
        const float src = static_cast<float>(src_c) / 255.0f;
        const float dst = static_cast<float>(dst_c) / 255.0f;
        const float out = (src * src_a + dst * dst_a * (1.0f - src_a)) / out_a;
        return static_cast<uint8_t>(std::clamp(out * 255.0f, 0.0f, 255.0f));
    };
    dst[0] = blend(b, dst[0]);
    dst[1] = blend(g, dst[1]);
    dst[2] = blend(r, dst[2]);
    dst[3] = static_cast<uint8_t>(std::clamp(out_a * 255.0f, 0.0f, 255.0f));
}

void DrawFilledRect(
    uint8_t* pixels,
    uint32_t width,
    uint32_t height,
    uint32_t pitch,
    uint32_t x0,
    uint32_t y0,
    uint32_t x1,
    uint32_t y1,
    uint8_t b,
    uint8_t g,
    uint8_t r,
    uint8_t a) noexcept {
    x0 = std::min(x0, width);
    x1 = std::min(x1, width);
    y0 = std::min(y0, height);
    y1 = std::min(y1, height);
    for (uint32_t y = y0; y < y1; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            PutPixel(pixels, pitch, x, y, b, g, r, a);
        }
    }
}

}  // namespace

void DrawPointerOnBGRA(
    uint8_t* pixels,
    uint32_t width,
    uint32_t height,
    uint32_t pitch,
    float u,
    float v,
    uint8_t ring_b,
    uint8_t ring_g,
    uint8_t ring_r) noexcept {
    if (!pixels || width == 0 || height == 0 || pitch < width * 4) {
        return;
    }

    const uint32_t px = static_cast<uint32_t>(
        std::clamp(u, 0.0f, 1.0f) * static_cast<float>(width - 1) + 0.5f);
    const uint32_t py = static_cast<uint32_t>(
        std::clamp(v, 0.0f, 1.0f) * static_cast<float>(height - 1) + 0.5f);

    DrawFilledRect(pixels, width, height, pitch, 0, py, width, py + 1, 255, 255, 255, 48);
    DrawFilledRect(pixels, width, height, pitch, px, 0, px + 1, height, 255, 255, 255, 48);

    constexpr uint32_t kRingRadius = 10;
    for (int dy = -static_cast<int>(kRingRadius); dy <= static_cast<int>(kRingRadius); ++dy) {
        for (int dx = -static_cast<int>(kRingRadius); dx <= static_cast<int>(kRingRadius); ++dx) {
            const int dist_sq = dx * dx + dy * dy;
            if (dist_sq < static_cast<int>((kRingRadius - 2) * (kRingRadius - 2)) ||
                dist_sq > static_cast<int>(kRingRadius * kRingRadius)) {
                continue;
            }
            const int x = static_cast<int>(px) + dx;
            const int y = static_cast<int>(py) + dy;
            if (x < 0 || y < 0 || x >= static_cast<int>(width) || y >= static_cast<int>(height)) {
                continue;
            }
            PutPixel(
                pixels,
                pitch,
                static_cast<uint32_t>(x),
                static_cast<uint32_t>(y),
                ring_b,
                ring_g,
                ring_r,
                255);
        }
    }

    DrawFilledRect(pixels, width, height, pitch, px - 3, py - 3, px + 4, py + 4, 255, 255, 255, 255);
    DrawFilledRect(pixels, width, height, pitch, px - 12, py, px + 13, py + 2, 255, 255, 255, 240);
    DrawFilledRect(pixels, width, height, pitch, px, py - 12, px + 2, py + 13, 255, 255, 255, 240);
}

}  // namespace vro