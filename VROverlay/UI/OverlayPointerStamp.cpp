#include "UI/OverlayPointerStamp.h"

namespace vro {

OverlayPointerStampState& GlobalOverlayPointerStampState() noexcept {
    static OverlayPointerStampState state;
    return state;
}

void OverlayPointerStampState::Set(
    size_t overlay_index,
    OverlayPointerSlot slot,
    bool valid,
    float u,
    float v) noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return;
    }
    const size_t slot_index = static_cast<size_t>(slot);
    if (slot_index >= kOverlayPointerSlotsPerOverlay) {
        return;
    }
    auto& entry = entries_[overlay_index][slot_index];
    entry.u.store(u, std::memory_order_relaxed);
    entry.v.store(v, std::memory_order_relaxed);
    entry.valid.store(valid, std::memory_order_release);
}

void OverlayPointerStampState::Clear(size_t overlay_index) noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return;
    }
    for (size_t slot = 0; slot < kOverlayPointerSlotsPerOverlay; ++slot) {
        Set(overlay_index, static_cast<OverlayPointerSlot>(slot), false, 0.0f, 0.0f);
    }
}

bool OverlayPointerStampState::Get(
    size_t overlay_index,
    OverlayPointerSlot slot,
    float& u,
    float& v) const noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return false;
    }
    const size_t slot_index = static_cast<size_t>(slot);
    if (slot_index >= kOverlayPointerSlotsPerOverlay) {
        return false;
    }
    const auto& entry = entries_[overlay_index][slot_index];
    if (!entry.valid.load(std::memory_order_acquire)) {
        return false;
    }
    u = entry.u.load(std::memory_order_relaxed);
    v = entry.v.load(std::memory_order_relaxed);
    return true;
}

bool OverlayPointerStampState::HasAny(size_t overlay_index) const noexcept {
    if (overlay_index >= kMaxOverlayPointerStamps) {
        return false;
    }
    for (size_t slot = 0; slot < kOverlayPointerSlotsPerOverlay; ++slot) {
        if (entries_[overlay_index][slot].valid.load(std::memory_order_acquire)) {
            return true;
        }
    }
    return false;
}

}  // namespace vro