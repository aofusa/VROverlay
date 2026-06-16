#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <immintrin.h>

namespace vro::bgra {

inline constexpr uint32_t RowPitch(uint32_t width) noexcept {
    return width * 4u;
}

inline void ScaleNearest(
    const uint8_t* src,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t src_pitch,
    uint8_t* dst,
    uint32_t dst_width,
    uint32_t dst_height,
    uint32_t dst_pitch,
    uint8_t alpha) {
    const uint32_t alpha32 = static_cast<uint32_t>(alpha) << 24;
    const __m256i alpha_mask = _mm256_set1_epi32(static_cast<int32_t>(0x00FFFFFFu));
    const __m256i alpha_or = _mm256_set1_epi32(static_cast<int32_t>(alpha32));

    const bool exact_half =
        src_width == dst_width * 2 && src_height == dst_height * 2;
    const bool exact_match =
        src_width == dst_width && src_height == dst_height;

    for (uint32_t dy = 0; dy < dst_height; ++dy) {
        const uint32_t sy = exact_match ? dy : (exact_half ? dy * 2 : (dy * src_height) / dst_height);
        const uint8_t* src_row = src + static_cast<size_t>(sy) * src_pitch;
        uint8_t* dst_row = dst + static_cast<size_t>(dy) * dst_pitch;

        uint32_t dx = 0;
        if (exact_half) {
            for (; dx + 8 <= dst_width; dx += 8) {
                alignas(32) uint32_t gathered[8]{};
                for (uint32_t i = 0; i < 8; ++i) {
                    gathered[i] = *reinterpret_cast<const uint32_t*>(
                        src_row + static_cast<size_t>((dx + i) * 2) * 4);
                }
                __m256i pix = _mm256_load_si256(reinterpret_cast<const __m256i*>(gathered));
                pix = _mm256_and_si256(pix, alpha_mask);
                pix = _mm256_or_si256(pix, alpha_or);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst_row + dx * 4), pix);
            }
        } else if (exact_match) {
            for (; dx + 8 <= dst_width; dx += 8) {
                __m256i pix = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src_row + dx * 4));
                pix = _mm256_and_si256(pix, alpha_mask);
                pix = _mm256_or_si256(pix, alpha_or);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst_row + dx * 4), pix);
            }
        }

        for (; dx < dst_width; ++dx) {
            const uint32_t sx = exact_match ? dx : (exact_half ? dx * 2 : (dx * src_width) / dst_width);
            uint32_t pixel = *reinterpret_cast<const uint32_t*>(
                src_row + static_cast<size_t>(sx) * 4);
            pixel = (pixel & 0x00FFFFFFu) | alpha32;
            *reinterpret_cast<uint32_t*>(dst_row + dx * 4) = pixel;
        }
    }
}

inline uint32_t SampleBgra(
    const uint8_t* src,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t src_pitch,
    float u,
    float v) noexcept {
    const float fx = u * static_cast<float>(src_width - 1);
    const float fy = v * static_cast<float>(src_height - 1);
    const int x0 = static_cast<int>(fx);
    const int y0 = static_cast<int>(fy);
    const int x1 = (std::min)(x0 + 1, static_cast<int>(src_width - 1));
    const int y1 = (std::min)(y0 + 1, static_cast<int>(src_height - 1));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const auto sample = [&](int x, int y) {
        const uint8_t* px = src + static_cast<size_t>(y) * src_pitch + static_cast<size_t>(x) * 4;
        return std::array<uint8_t, 4>{px[0], px[1], px[2], px[3]};
    };
    const auto c00 = sample(x0, y0);
    const auto c10 = sample(x1, y0);
    const auto c01 = sample(x0, y1);
    const auto c11 = sample(x1, y1);

    uint8_t out[4]{};
    for (int channel = 0; channel < 3; ++channel) {
        const float top =
            static_cast<float>(c00[channel]) * (1.0f - tx) + static_cast<float>(c10[channel]) * tx;
        const float bottom =
            static_cast<float>(c01[channel]) * (1.0f - tx) + static_cast<float>(c11[channel]) * tx;
        out[channel] = static_cast<uint8_t>(top * (1.0f - ty) + bottom * ty + 0.5f);
    }
    return static_cast<uint32_t>(out[0]) | (static_cast<uint32_t>(out[1]) << 8) |
           (static_cast<uint32_t>(out[2]) << 16);
}

inline void ScaleLinear(
    const uint8_t* src,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t src_pitch,
    uint8_t* dst,
    uint32_t dst_width,
    uint32_t dst_height,
    uint32_t dst_pitch,
    uint8_t alpha) {
    if (src_width == dst_width && src_height == dst_height) {
        ScaleNearest(src, src_width, src_height, src_pitch, dst, dst_width, dst_height, dst_pitch, alpha);
        return;
    }

    const uint32_t alpha32 = static_cast<uint32_t>(alpha) << 24;
    for (uint32_t dy = 0; dy < dst_height; ++dy) {
        const float v =
            dst_height > 1 ? static_cast<float>(dy) / static_cast<float>(dst_height - 1) : 0.0f;
        uint8_t* dst_row = dst + static_cast<size_t>(dy) * dst_pitch;
        for (uint32_t dx = 0; dx < dst_width; ++dx) {
            const float u =
                dst_width > 1 ? static_cast<float>(dx) / static_cast<float>(dst_width - 1) : 0.0f;
            uint32_t pixel = SampleBgra(src, src_width, src_height, src_pitch, u, v);
            pixel = (pixel & 0x00FFFFFFu) | alpha32;
            *reinterpret_cast<uint32_t*>(dst_row + static_cast<size_t>(dx) * 4) = pixel;
        }
    }
}

}  // namespace vro::bgra