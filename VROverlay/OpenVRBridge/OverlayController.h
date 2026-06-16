#pragma once

#include "Config/ConfigManager.h"

#include <cstddef>
#include <openvr.h>
#include <vector>

namespace vro {

struct GrabReleaseContext {
    const vr::HmdMatrix34_t* attach_controller_world = nullptr;
    const vr::HmdMatrix34_t* hmd_world = nullptr;
};

struct OverlayRuntimeState {
    bool visible = true;
    float opacity = 1.0f;
    float width_meters = 0.20f;
    HandAttachMode attach = HandAttachMode::RightPalm;
    float attach_offset_x = 0.0f;
    float attach_offset_y = 0.0f;
    float attach_offset_z = 0.0f;
    vr::HmdMatrix34_t attach_transform{};
    bool has_custom_attach_transform = false;
    float world_x = 0.0f;
    float world_y = 1.2f;
    float world_z = -1.5f;
    vr::HmdMatrix34_t world_transform{};
    bool has_custom_world = false;
    bool has_world_rotation = false;
    bool align_world_to_hmd_pending = false;
    bool grab_active = false;
    uint32_t grab_device = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t grab_relative{};
    float grab_depth_offset = 0.0f;
    bool grab_resize_tracking = false;
    float grab_resize_last_forward_pos = 0.0f;
};

class OverlayController {
public:
    void Configure(const std::vector<OverlayConfig>& configs);

    [[nodiscard]] size_t Count() const noexcept { return states_.size(); }
    [[nodiscard]] const OverlayRuntimeState& State(size_t index) const noexcept;
    [[nodiscard]] OverlayRuntimeState& MutableState(size_t index) noexcept;

    void ToggleVisible(size_t index) noexcept;
    void AdjustOpacity(size_t index, float delta) noexcept;
    void CycleAttachMode(size_t index) noexcept;
    void BeginGrab(
        size_t index,
        uint32_t device_index,
        const vr::HmdMatrix34_t& controller_world,
        const vr::HmdMatrix34_t& overlay_world) noexcept;
    void UpdateGrabTransform(size_t index, const vr::HmdMatrix34_t& controller_world) noexcept;
    void NudgeGrabDepth(size_t index, float delta_meters) noexcept;
    void UpdateGrabResize(
        size_t index,
        const vr::HmdMatrix34_t& controller_world,
        bool resize_armed) noexcept;
    void EndGrab(size_t index, const GrabReleaseContext& release = {}) noexcept;
    [[nodiscard]] bool ResetOverlayPlacement(size_t index) noexcept;
    void SyncToConfig(size_t index, OverlayConfig& config) const noexcept;

    static void ApplyAttachPlacementDefaults(OverlayRuntimeState& state) noexcept;
    static void SyncWorldTranslation(OverlayRuntimeState& state) noexcept;

private:

    std::vector<OverlayRuntimeState> states_;
};

}  // namespace vro