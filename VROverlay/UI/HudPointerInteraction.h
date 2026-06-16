#pragma once

#include "OpenVRBridge/OverlayController.h"
#include "UI/WristHudLayout.h"

#include <cstddef>

namespace vro {

struct HudInteractionResult {
    bool overlay_dirty = false;
    bool display_mode_changed = false;
    WristHudDisplayMode display_mode = WristHudDisplayMode::Minimal;
};

class HudPointerInteraction {
public:
    void Reset() noexcept;

    HudInteractionResult Update(
        const WristHudModel& model,
        const HudPointerSample& pointer,
        bool trigger_pressed,
        OverlayController& controller,
        size_t overlay_index,
        WristHudDisplayMode display_mode) noexcept;

    [[nodiscard]] HudPointerVisual Visual() const noexcept;

private:
    HudParameter hover_ = HudParameter::None;
    HudParameter active_ = HudParameter::None;
    bool trigger_was_pressed_ = false;
    int last_slider_segment_ = -1;
    HudPointerSample pointer_{};
};

}  // namespace vro