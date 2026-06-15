#include "UI/HudPointerInteraction.h"



namespace vro {

void HudPointerInteraction::Reset() noexcept {
    hover_ = HudParameter::None;
    active_ = HudParameter::None;
    trigger_was_pressed_ = false;
    last_attach_segment_ = -1;
    pointer_ = {};
}

HudInteractionResult HudPointerInteraction::Update(
    const WristHudModel& model,
    const HudPointerSample& pointer,
    bool trigger_pressed,
    OverlayController& controller,
    size_t overlay_index,
    bool hud_enabled) noexcept {
    HudInteractionResult result{.hud_enabled = hud_enabled};

    if (pointer.valid) {
        pointer_ = pointer;
        hover_ = HitTestHudParameter(model, pointer.u, pointer.v);
    } else {
        hover_ = HudParameter::None;
    }

    if (trigger_pressed && !trigger_was_pressed_) {
        if (hover_ != HudParameter::None) {
            active_ = hover_;
            last_attach_segment_ = -1;
        }
    }

    if (trigger_pressed && active_ != HudParameter::None && pointer.valid) {
        const auto* row = FindHudParameterRow(model, active_);
        if (row) {
            if (active_ == HudParameter::Attach) {
                const float t = NormalizeSliderU(*row, pointer.u);
                const int segment = static_cast<int>(t * 6.0f);
                const int clamped = segment > 5 ? 5 : segment;
                if (clamped != last_attach_segment_) {
                    last_attach_segment_ = clamped;
                    bool next_hud = hud_enabled;
                    if (ApplyHudParameterAtU(
                            active_,
                            pointer.u,
                            model,
                            controller,
                            overlay_index,
                            hud_enabled,
                            next_hud)) {
                        result.overlay_dirty = true;
                    }
                    if (next_hud != hud_enabled) {
                        result.hud_enabled_changed = true;
                        result.hud_enabled = next_hud;
                    }
                }
            } else if (active_ == HudParameter::Opacity) {
                bool next_hud = hud_enabled;
                if (ApplyHudParameterAtU(
                        active_,
                        pointer.u,
                        model,
                        controller,
                        overlay_index,
                        hud_enabled,
                        next_hud)) {
                    result.overlay_dirty = true;
                }
                if (next_hud != hud_enabled) {
                    result.hud_enabled_changed = true;
                    result.hud_enabled = next_hud;
                }
            } else {
                bool next_hud = hud_enabled;
                if (ApplyHudParameterAtU(
                        active_,
                        pointer.u,
                        model,
                        controller,
                        overlay_index,
                        hud_enabled,
                        next_hud)) {
                    result.overlay_dirty = true;
                }
                if (next_hud != hud_enabled) {
                    result.hud_enabled_changed = true;
                    result.hud_enabled = next_hud;
                }
            }
        }
    }

    if (!trigger_pressed && trigger_was_pressed_) {
        active_ = HudParameter::None;
        last_attach_segment_ = -1;
    }

    trigger_was_pressed_ = trigger_pressed;
    return result;
}

HudPointerVisual HudPointerInteraction::Visual() const noexcept {
    HudPointerVisual visual{};
    visual.pointer_valid = pointer_.valid;
    visual.pointer_u = pointer_.u;
    visual.pointer_v = pointer_.v;
    visual.hover = hover_;
    visual.active = active_;
    if (pointer_.valid && active_ != HudParameter::None) {
        visual.slider_u = pointer_.u;
    } else if (pointer_.valid && hover_ != HudParameter::None) {
        visual.slider_u = pointer_.u;
    }
    return visual;
}

}  // namespace vro