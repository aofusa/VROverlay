#pragma once

#include "OpenVRBridge/OverlayController.h"
#include "UI/WristHudLayout.h"

#include <cstddef>

namespace vro {

struct HudInteractionResult {
    bool overlay_dirty = false;
    bool hud_enabled_changed = false;
    bool hud_enabled = true;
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
        bool hud_enabled) noexcept;

    [[nodiscard]] HudPointerVisual Visual() const noexcept;

private:
    HudParameter hover_ = HudParameter::None;
    HudParameter active_ = HudParameter::None;
    bool trigger_was_pressed_ = false;
    int last_slider_segment_ = -1;
    HudPointerSample pointer_{};
};

}  // namespace vro