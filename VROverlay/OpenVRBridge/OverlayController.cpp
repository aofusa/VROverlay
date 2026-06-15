#include "OpenVRBridge/OverlayController.h"
#include "Config/OverlayAttach.h"
#include "OpenVRBridge/OverlayPlacement.h"

#include <algorithm>

namespace vro {

void OverlayController::Configure(const std::vector<OverlayConfig>& configs) {
    states_.clear();
    states_.reserve(configs.size());
    for (const auto& cfg : configs) {
        OverlayRuntimeState state{
            .visible = cfg.visible,
            .opacity = cfg.opacity,
            .attach = cfg.hand_attach,
            .attach_offset_x = cfg.pos_x,
            .attach_offset_y = cfg.pos_y,
            .attach_offset_z = cfg.pos_z,
            .world_x = cfg.has_custom_placement ? cfg.place_x : cfg.pos_x,
            .world_y = cfg.has_custom_placement ? cfg.place_y : cfg.pos_y,
            .world_z = cfg.has_custom_placement ? cfg.place_z : cfg.pos_z,
            .has_custom_world = cfg.has_custom_placement || HandAttachIsWorldFixed(cfg.hand_attach)};
        states_.push_back(state);
    }
}

const OverlayRuntimeState& OverlayController::State(size_t index) const noexcept {
    static const OverlayRuntimeState kEmpty{};
    if (index >= states_.size()) {
        return kEmpty;
    }
    return states_[index];
}

OverlayRuntimeState& OverlayController::MutableState(size_t index) noexcept {
    static OverlayRuntimeState kEmpty{};
    if (index >= states_.size()) {
        return kEmpty;
    }
    return states_[index];
}

void OverlayController::ToggleVisible(size_t index) noexcept {
    if (index >= states_.size()) {
        return;
    }
    states_[index].visible = !states_[index].visible;
}

void OverlayController::AdjustOpacity(size_t index, float delta) noexcept {
    if (index >= states_.size()) {
        return;
    }
    states_[index].opacity = std::clamp(states_[index].opacity + delta, 0.0f, 1.0f);
}

void OverlayController::CycleAttachMode(size_t index) noexcept {
    if (index >= states_.size()) {
        return;
    }
    states_[index].attach = CycleHandAttachMode(states_[index].attach);
    if (HandAttachIsWorldFixed(states_[index].attach)) {
        states_[index].has_custom_world = true;
    }
}

void OverlayController::BeginGrab(size_t index) noexcept {
    if (index >= states_.size()) {
        return;
    }
    states_[index].grab_active = true;
}

void OverlayController::EndGrab(size_t index) noexcept {
    if (index >= states_.size()) {
        return;
    }
    states_[index].grab_active = false;
}

void OverlayController::ApplyGrabDelta(size_t index, float dx, float dy, float dz) noexcept {
    if (index >= states_.size() || !states_[index].grab_active) {
        return;
    }
    auto& state = states_[index];
    const PlacementDelta delta{.x = dx, .y = dy, .z = dz};
    if (HandAttachIsWorldFixed(state.attach)) {
        AccumulateOffset(state.world_x, state.world_y, state.world_z, delta);
        state.has_custom_world = true;
    } else {
        AccumulateOffset(
            state.attach_offset_x,
            state.attach_offset_y,
            state.attach_offset_z,
            delta);
    }
}

void OverlayController::SyncToConfig(size_t index, OverlayConfig& config) const noexcept {
    if (index >= states_.size()) {
        return;
    }
    const auto& state = states_[index];
    config.visible = state.visible;
    config.opacity = state.opacity;
    config.hand_attach = state.attach;
    config.pos_x = state.attach_offset_x;
    config.pos_y = state.attach_offset_y;
    config.pos_z = state.attach_offset_z;
    if (state.has_custom_world) {
        config.place_x = state.world_x;
        config.place_y = state.world_y;
        config.place_z = state.world_z;
        config.has_custom_placement = true;
    }
}

}  // namespace vro