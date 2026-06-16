#include "UI/HudPointerInteraction.h"



namespace vro {

void HudPointerInteraction::Reset() noexcept {
    hover_ = HudParameter::None;
    active_ = HudParameter::None;
    trigger_was_pressed_ = false;
    last_slider_segment_ = -1;
    pointer_ = {};
}

HudInteractionResult HudPointerInteraction::Update(
    const WristHudModel& model,
    const HudPointerSample& pointer,
    bool trigger_pressed,
    OverlayController& controller,
    size_t overlay_index,
    WristHudDisplayMode display_mode) noexcept {
    HudInteractionResult result{.display_mode = display_mode};

    if (pointer.valid) {
        pointer_ = pointer;
        hover_ = HitTestHudParameter(model, pointer.u, pointer.v);
    } else {
        hover_ = HudParameter::None;
        pointer_ = {};
    }

    if (trigger_pressed && !trigger_was_pressed_) {
        if (hover_ == HudParameter::Visible) {
            WristHudDisplayMode next_mode = display_mode;
            if (ApplyHudParameterToggle(
                    HudParameter::Visible,
                    model,
                    controller,
                    overlay_index,
                    display_mode,
                    next_mode)) {
                result.overlay_dirty = true;
            }
            if (next_mode != display_mode) {
                result.display_mode_changed = true;
                result.display_mode = next_mode;
            }
        } else if (hover_ != HudParameter::None) {
            active_ = hover_;
            last_slider_segment_ = -1;
        }
    }

    if (trigger_pressed && active_ != HudParameter::None && active_ != HudParameter::Visible &&
        pointer.valid) {
        const auto* row = FindHudParameterRow(model, active_);
        if (row) {
            if (active_ == HudParameter::Opacity) {
                WristHudDisplayMode next_mode = display_mode;
                if (ApplyHudParameterAtU(
                        active_,
                        pointer.u,
                        model,
                        controller,
                        overlay_index,
                        display_mode,
                        next_mode)) {
                    result.overlay_dirty = true;
                }
                if (next_mode != display_mode) {
                    result.display_mode_changed = true;
                    result.display_mode = next_mode;
                }
            } else {
                const float t = NormalizeSliderU(*row, pointer.u);
                int segment = 0;
                if (active_ == HudParameter::Attach) {
                    segment = static_cast<int>(t * 6.0f);
                    if (segment > 5) {
                        segment = 5;
                    }
                } else {
                    segment = t >= 0.5f ? 1 : 0;
                }
                if (segment != last_slider_segment_) {
                    last_slider_segment_ = segment;
                    WristHudDisplayMode next_mode = display_mode;
                    if (ApplyHudParameterAtU(
                            active_,
                            pointer.u,
                            model,
                            controller,
                            overlay_index,
                            display_mode,
                            next_mode)) {
                        result.overlay_dirty = true;
                    }
                    if (next_mode != display_mode) {
                        result.display_mode_changed = true;
                        result.display_mode = next_mode;
                    }
                }
            }
        }
    }

    if (!trigger_pressed && trigger_was_pressed_) {
        if (active_ == HudParameter::OpenSettings &&
            pointer_.valid &&
            FindHudParameterRow(model, HudParameter::OpenSettings)) {
            WristHudDisplayMode next_mode = display_mode;
            if (ApplyHudParameterAtU(
                    HudParameter::OpenSettings,
                    0.75f,
                    model,
                    controller,
                    overlay_index,
                    display_mode,
                    next_mode)) {
                result.display_mode_changed = true;
                result.display_mode = next_mode;
            }
        }
        active_ = HudParameter::None;
        last_slider_segment_ = -1;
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