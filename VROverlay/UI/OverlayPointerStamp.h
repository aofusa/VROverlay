#pragma once

#include <atomic>
#include <cstddef>

namespace vro {

inline constexpr size_t kMaxOverlayPointerStamps = 8;
inline constexpr size_t kOverlayPointerSlotsPerOverlay = 2;

enum class OverlayPointerSlot : size_t {
    Left = 0,
    Right = 1,
};

class OverlayPointerStampState {
public:
    void Set(
        size_t overlay_index,
        OverlayPointerSlot slot,
        bool valid,
        float u,
        float v) noexcept;
    void Clear(size_t overlay_index) noexcept;
    [[nodiscard]] bool Get(
        size_t overlay_index,
        OverlayPointerSlot slot,
        float& u,
        float& v) const noexcept;
    [[nodiscard]] bool HasAny(size_t overlay_index) const noexcept;

private:
    struct Entry {
        std::atomic<bool> valid{false};
        std::atomic<float> u{0.0f};
        std::atomic<float> v{0.0f};
    };

    Entry entries_[kMaxOverlayPointerStamps][kOverlayPointerSlotsPerOverlay]{};
};

[[nodiscard]] OverlayPointerStampState& GlobalOverlayPointerStampState() noexcept;

}  // namespace vro