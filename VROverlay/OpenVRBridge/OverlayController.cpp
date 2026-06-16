#include "OpenVRBridge/OverlayController.h"
#include "Config/OverlayAttach.h"
#include "OpenVRBridge/HandAttachTransform.h"
#include "OpenVRBridge/OverlayPlacement.h"
#include "OpenVRBridge/TransformMath.h"

#include <algorithm>

namespace vro {
namespace {

bool UsesHandController(HandAttachMode mode) noexcept {
    return HandAttachUsesLeftController(mode) || HandAttachUsesRightController(mode);
}

void NormalizeLegacyHandOffsets(OverlayRuntimeState& state) noexcept {
    if (!UsesHandController(state.attach)) {
        return;
    }
    const bool legacy_head_distance =
        state.attach_offset_x == 0.0f && state.attach_offset_y == 0.0f &&
        state.attach_offset_z <= -1.0f;
    if (legacy_head_distance) {
        state.attach_offset_z = 0.0f;
    }
}

vr::HmdMatrix34_t AttachTransformFromConfig(const OverlayConfig& cfg) noexcept {
    vr::HmdMatrix34_t matrix{};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            matrix.m[row][col] = cfg.attach_transform[row][col];
        }
    }
    return matrix;
}

void AttachTransformToConfig(const vr::HmdMatrix34_t& matrix, OverlayConfig& cfg) noexcept {
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            cfg.attach_transform[row][col] = matrix.m[row][col];
        }
    }
}

void ClearCustomAttachTransform(OverlayRuntimeState& state) noexcept {
    state.has_custom_attach_transform = false;
    state.attach_transform = {};
}

void ResetPlacementDefaults(OverlayRuntimeState& state) noexcept {
    ClearCustomAttachTransform(state);
    state.grab_depth_offset = 0.0f;
    state.width_meters = WidthForAttachMode(state.attach);
    switch (state.attach) {
        case HandAttachMode::None:
            state.attach_offset_x = 0.0f;
            state.attach_offset_y = 1.5f;
            state.attach_offset_z = -1.5f;
            state.has_custom_world = false;
            state.has_world_rotation = false;
            state.world_x = state.attach_offset_x;
            state.world_y = state.attach_offset_y;
            state.world_z = state.attach_offset_z;
            state.world_transform =
                TranslationTransform(state.world_x, state.world_y, state.world_z);
            break;
        case HandAttachMode::WorldFixed:
            state.world_x = 0.0f;
            state.world_y = 1.2f;
            state.world_z = -1.5f;
            state.world_transform =
                TranslationTransform(state.world_x, state.world_y, state.world_z);
            state.has_custom_world = true;
            state.has_world_rotation = false;
            break;
        case HandAttachMode::RightPalm:
        case HandAttachMode::RightDorsal:
        case HandAttachMode::LeftPalm:
        case HandAttachMode::LeftDorsal:
            state.attach_offset_x = 0.0f;
            state.attach_offset_y = 0.0f;
            state.attach_offset_z = 0.0f;
            state.has_custom_world = false;
            state.has_world_rotation = false;
            break;
    }
}

}  // namespace

void OverlayController::SyncWorldTranslation(OverlayRuntimeState& state) noexcept {
    ExtractTranslation(state.world_transform, state.world_x, state.world_y, state.world_z);
}

void OverlayController::ApplyAttachPlacementDefaults(OverlayRuntimeState& state) noexcept {
    ClearCustomAttachTransform(state);
    state.width_meters = WidthForAttachMode(state.attach);
    switch (state.attach) {
        case HandAttachMode::None:
            state.attach_offset_x = 0.0f;
            state.attach_offset_y = 1.5f;
            state.attach_offset_z = -1.5f;
            break;
        case HandAttachMode::WorldFixed:
            if (!state.has_custom_world) {
                state.world_x = 0.0f;
                state.world_y = 1.2f;
                state.world_z = -1.5f;
                state.world_transform = TranslationTransform(state.world_x, state.world_y, state.world_z);
                state.has_world_rotation = false;
            }
            state.has_custom_world = true;
            break;
        case HandAttachMode::RightPalm:
        case HandAttachMode::RightDorsal:
        case HandAttachMode::LeftPalm:
        case HandAttachMode::LeftDorsal:
            state.attach_offset_x = 0.0f;
            state.attach_offset_y = 0.0f;
            state.attach_offset_z = 0.0f;
            break;
    }
}

void OverlayController::Configure(const std::vector<OverlayConfig>& configs) {
    states_.clear();
    states_.reserve(configs.size());
    for (const auto& cfg : configs) {
        OverlayRuntimeState state{
            .visible = cfg.visible,
            .opacity = cfg.opacity,
            .width_meters = cfg.width_meters > 0.0f
                ? cfg.width_meters
                : WidthForAttachMode(cfg.hand_attach),
            .attach = cfg.hand_attach,
            .attach_offset_x = cfg.pos_x,
            .attach_offset_y = cfg.pos_y,
            .attach_offset_z = cfg.pos_z,
            .world_x = cfg.has_custom_placement ? cfg.place_x : cfg.pos_x,
            .world_y = cfg.has_custom_placement ? cfg.place_y : cfg.pos_y,
            .world_z = cfg.has_custom_placement ? cfg.place_z : cfg.pos_z,
            .has_custom_world = cfg.has_custom_placement || HandAttachIsWorldFixed(cfg.hand_attach)};
        state.world_transform = TranslationTransform(state.world_x, state.world_y, state.world_z);
        if (cfg.has_custom_attach_transform) {
            state.has_custom_attach_transform = true;
            state.attach_transform = AttachTransformFromConfig(cfg);
        }
        NormalizeLegacyHandOffsets(state);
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
    ApplyAttachPlacementDefaults(states_[index]);
}

void OverlayController::BeginGrab(
    size_t index,
    uint32_t device_index,
    const vr::HmdMatrix34_t& controller_world,
    const vr::HmdMatrix34_t& overlay_world) noexcept {
    if (index >= states_.size()) {
        return;
    }
    auto& state = states_[index];
    state.grab_active = true;
    state.grab_device = device_index;
    state.grab_relative = Multiply34(InvertRigidTransform(controller_world), overlay_world);
    state.grab_depth_offset = 0.0f;
    state.grab_resize_tracking = false;
    state.grab_resize_last_forward_pos = 0.0f;
    state.world_transform = overlay_world;
    SyncWorldTranslation(state);
    state.has_custom_world = true;
    state.has_world_rotation = true;
}

void OverlayController::UpdateGrabTransform(
    size_t index,
    const vr::HmdMatrix34_t& controller_world) noexcept {
    if (index >= states_.size() || !states_[index].grab_active) {
        return;
    }
    auto& state = states_[index];
    state.world_transform = ComposeGrabTransform(controller_world, state.grab_relative);
    if (state.grab_depth_offset != 0.0f) {
        TranslateAlongLocalAxis(state.world_transform, 2, state.grab_depth_offset);
    }
    SyncWorldTranslation(state);
    state.has_custom_world = true;
    state.has_world_rotation = true;
}

void OverlayController::NudgeGrabDepth(size_t index, float delta_meters) noexcept {
    if (index >= states_.size() || !states_[index].grab_active || delta_meters == 0.0f) {
        return;
    }
    auto& state = states_[index];
    state.grab_depth_offset += delta_meters;
    TranslateAlongLocalAxis(state.world_transform, 2, delta_meters);
    SyncWorldTranslation(state);
}

void OverlayController::UpdateGrabResize(
    size_t index,
    const vr::HmdMatrix34_t& controller_world,
    bool resize_armed) noexcept {
    if (index >= states_.size() || !states_[index].grab_active) {
        return;
    }
    auto& state = states_[index];
    constexpr float kMinWidth = 0.08f;
    constexpr float kMaxWidth = 3.0f;
    constexpr float kResizeSensitivity = 2.5f;

    const float forward_pos = ProjectOntoAxis(controller_world, 2);
    if (!resize_armed) {
        if (state.grab_resize_tracking) {
            state.grab_relative =
                Multiply34(InvertRigidTransform(controller_world), state.world_transform);
        }
        state.grab_resize_tracking = false;
        return;
    }
    if (!state.grab_resize_tracking) {
        state.grab_resize_tracking = true;
        state.grab_resize_last_forward_pos = forward_pos;
        return;
    }

    const float delta = (forward_pos - state.grab_resize_last_forward_pos) * kResizeSensitivity;
    state.grab_resize_last_forward_pos = forward_pos;
    if (delta != 0.0f) {
        state.width_meters = std::clamp(state.width_meters + delta, kMinWidth, kMaxWidth);
    }
}

void OverlayController::EndGrab(size_t index, const GrabReleaseContext& release) noexcept {
    if (index >= states_.size()) {
        return;
    }
    auto& state = states_[index];
    if (!state.grab_active) {
        return;
    }

    if (HandAttachIsWorldFixed(state.attach)) {
        state.has_custom_world = true;
        state.has_world_rotation = true;
        SyncWorldTranslation(state);
    } else if (UsesHandController(state.attach) && release.attach_controller_world != nullptr) {
        const auto device_to_overlay = ComputeAttachRelativeTransform(
            *release.attach_controller_world,
            state.world_transform);
        state.attach_transform = device_to_overlay;
        state.has_custom_attach_transform = true;
        ExtractHandAttachOffsets(
            state.attach,
            device_to_overlay,
            state.attach_offset_x,
            state.attach_offset_y,
            state.attach_offset_z);
        state.has_world_rotation = false;
        state.has_custom_world = false;
    } else if (HandAttachIsHeadAnchored(state.attach) && release.hmd_world != nullptr) {
        const auto hmd_to_overlay = ComputeAttachRelativeTransform(
            *release.hmd_world,
            state.world_transform);
        state.attach_transform = hmd_to_overlay;
        state.has_custom_attach_transform = true;
        ExtractHeadAnchoredOffsets(
            *release.hmd_world,
            state.world_transform,
            state.attach_offset_x,
            state.attach_offset_y,
            state.attach_offset_z);
        state.has_world_rotation = false;
        state.has_custom_world = false;
    }

    state.grab_active = false;
    state.grab_device = vr::k_unTrackedDeviceIndexInvalid;
    state.grab_relative = {};
    state.grab_depth_offset = 0.0f;
    state.grab_resize_tracking = false;
    state.grab_resize_last_forward_pos = 0.0f;
}

bool OverlayController::ResetOverlayPlacement(size_t index) noexcept {
    if (index >= states_.size()) {
        return false;
    }
    auto& state = states_[index];
    if (state.grab_active) {
        return false;
    }
    ResetPlacementDefaults(state);
    return true;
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
    config.width_meters = state.width_meters;
    if (state.has_custom_world) {
        config.place_x = state.world_x;
        config.place_y = state.world_y;
        config.place_z = state.world_z;
        config.has_custom_placement = true;
    } else {
        config.has_custom_placement = false;
    }
    if (state.has_custom_attach_transform) {
        config.has_custom_attach_transform = true;
        AttachTransformToConfig(state.attach_transform, config);
    } else {
        config.has_custom_attach_transform = false;
    }
}

}  // namespace vro