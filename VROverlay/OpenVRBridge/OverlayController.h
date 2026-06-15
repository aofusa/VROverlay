#pragma once

#include "Config/ConfigManager.h"

#include <cstddef>
#include <vector>

namespace vro {

struct OverlayRuntimeState {
    bool visible = true;
    float opacity = 1.0f;
    HandAttachMode attach = HandAttachMode::RightPalm;
    float attach_offset_x = 0.0f;
    float attach_offset_y = 0.0f;
    float attach_offset_z = 0.0f;
    float world_x = 0.0f;
    float world_y = 1.2f;
    float world_z = -1.5f;
    bool has_custom_world = false;
    bool grab_active = false;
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
    void BeginGrab(size_t index) noexcept;
    void EndGrab(size_t index) noexcept;
    void ApplyGrabDelta(size_t index, float dx, float dy, float dz) noexcept;
    void SyncToConfig(size_t index, OverlayConfig& config) const noexcept;

    static void ApplyAttachPlacementDefaults(OverlayRuntimeState& state) noexcept;

private:
    std::vector<OverlayRuntimeState> states_;
};

}  // namespace vro