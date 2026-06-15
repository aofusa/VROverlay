#pragma once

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

}  // namespace vro::bgra