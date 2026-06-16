#pragma once

#include <atomic>
#include <cstddef>

namespace vro {

inline constexpr size_t kMaxOverlayPointerStamps = 8;

class OverlayPointerStampState {
public:
    void Set(size_t overlay_index, bool valid, float u, float v) noexcept;
    void Clear(size_t overlay_index) noexcept;
    [[nodiscard]] bool Get(size_t overlay_index, float& u, float& v) const noexcept;

private:
    struct Entry {
        std::atomic<bool> valid{false};
        std::atomic<float> u{0.0f};
        std::atomic<float> v{0.0f};
    };

    Entry entries_[kMaxOverlayPointerStamps]{};
};

[[nodiscard]] OverlayPointerStampState& GlobalOverlayPointerStampState() noexcept;

}  // namespace vro