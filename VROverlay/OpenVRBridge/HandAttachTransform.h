#pragma once

#include "Config/ConfigManager.h"
#include "OpenVRBridge/TransformMath.h"

namespace vro {

[[nodiscard]] vr::HmdMatrix34_t HandAttachBaseTransform(HandAttachMode mode) noexcept;
[[nodiscard]] vr::HmdMatrix34_t MakeLeftWristHudTransform() noexcept;
[[nodiscard]] vr::HmdMatrix34_t MakeHmdFacingTransform(
    const vr::HmdMatrix34_t& hmd,
    float forward_distance = 1.5f) noexcept;

void ExtractHandAttachOffsets(
    HandAttachMode mode,
    const vr::HmdMatrix34_t& device_to_overlay,
    float& offset_x,
    float& offset_y,
    float& offset_z) noexcept;

void ExtractHeadAnchoredOffsets(
    const vr::HmdMatrix34_t& hmd_world,
    const vr::HmdMatrix34_t& overlay_world,
    float& pos_x,
    float& pos_y,
    float& pos_z) noexcept;

[[nodiscard]] vr::HmdMatrix34_t ComputeAttachRelativeTransform(
    const vr::HmdMatrix34_t& anchor_world,
    const vr::HmdMatrix34_t& overlay_world) noexcept;

}  // namespace vro