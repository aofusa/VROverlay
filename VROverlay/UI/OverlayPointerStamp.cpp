#include "UI/OverlayPointerStamp.h"

namespace vro {

OverlayPointerStampState& GlobalOverlayPointerStampState() noexcept {
    static OverlayPointerStampState state;
    return state;
}

void OverlayPointerStampState::Set(
    size_t overlay_index,
    bool valid,
    float u,
    float v) noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return;
    }
    auto& entry = entries_[overlay_index];
    entry.u.store(u, std::memory_order_relaxed);
    entry.v.store(v, std::memory_order_relaxed);
    entry.valid.store(valid, std::memory_order_release);
}

void OverlayPointerStampState::Clear(size_t overlay_index) noexcept {
    Set(overlay_index, false, 0.0f, 0.0f);
}

bool OverlayPointerStampState::Get(size_t overlay_index, float& u, float& v) const noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return false;
    }
    const auto& entry = entries_[overlay_index];
    if (!entry.valid.load(std::memory_order_acquire)) {
        return false;
    }
    u = entry.u.load(std::memory_order_relaxed);
    v = entry.v.load(std::memory_order_relaxed);
    return true;
}

}  // namespace vro