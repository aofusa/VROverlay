#include "OpenVRBridge/HandAttachTransform.h"

#include "Config/OverlayAttach.h"

#include <algorithm>
#include <cmath>

namespace vro {
namespace {

vr::HmdMatrix34_t MakeLeftWristTransform() noexcept {
    vr::HmdMatrix34_t wrist{};
    wrist.m[0][0] = 1.0f;
    wrist.m[1][1] = 0.0f;
    wrist.m[1][2] = 1.0f;
    wrist.m[2][1] = -1.0f;
    wrist.m[2][2] = 0.0f;
    wrist.m[0][3] = 0.05f;
    wrist.m[1][3] = -0.03f;
    wrist.m[2][3] = 0.02f;
    return wrist;
}

vr::HmdMatrix34_t MakeRightHandPalmTransform() noexcept {
    vr::HmdMatrix34_t hand = MakeLeftWristTransform();
    hand.m[0][3] = -hand.m[0][3];
    hand.m[1][3] = -hand.m[1][3];
    hand.m[2][3] = 0.06f;
    return hand;
}

vr::HmdMatrix34_t MakeRightHandDorsalTransform() noexcept {
    vr::HmdMatrix34_t hand{};
    hand.m[0][2] = 1.0f;
    hand.m[1][1] = 1.0f;
    hand.m[2][0] = 1.0f;
    hand.m[2][3] = -0.03f;
    return hand;
}

vr::HmdMatrix34_t MakeLeftHandDorsalTransform() noexcept {
    vr::HmdMatrix34_t hand{};
    hand.m[0][2] = -1.0f;
    hand.m[1][1] = 1.0f;
    hand.m[2][0] = -1.0f;
    hand.m[2][3] = -0.03f;
    return hand;
}

vr::HmdMatrix34_t BuildLeftWristHudTransform() noexcept {
    const auto palm = MakeLeftWristTransform();
    vr::HmdMatrix34_t hand{};
    hand.m[0][2] = -1.0f;
    hand.m[1][1] = 1.0f;
    hand.m[2][0] = -1.0f;
    hand.m[0][3] = -palm.m[0][3];
    hand.m[1][3] = palm.m[1][3];
    hand.m[2][3] = palm.m[2][3];
    return hand;
}

}  // namespace

vr::HmdMatrix34_t MakeLeftWristHudTransform() noexcept {
    return BuildLeftWristHudTransform();
}

vr::HmdMatrix34_t MakeHmdFacingTransform(
    const vr::HmdMatrix34_t& hmd,
    float forward_distance) noexcept {
    vr::HmdMatrix34_t out = hmd;
    const float forward_x = -hmd.m[0][2];
    const float forward_y = -hmd.m[1][2];
    const float forward_z = -hmd.m[2][2];
    const float distance = forward_distance > 0.1f ? forward_distance : 1.5f;
    out.m[0][3] = hmd.m[0][3] + forward_x * distance;
    out.m[1][3] = hmd.m[1][3] + forward_y * distance;
    out.m[2][3] = hmd.m[2][3] + forward_z * distance;
    return out;
}

vr::HmdMatrix34_t HandAttachBaseTransform(HandAttachMode mode) noexcept {
    switch (mode) {
        case HandAttachMode::RightDorsal:
            return MakeRightHandDorsalTransform();
        case HandAttachMode::RightPalm:
            return MakeRightHandPalmTransform();
        case HandAttachMode::LeftDorsal:
            return MakeLeftHandDorsalTransform();
        case HandAttachMode::LeftPalm:
            return MakeLeftWristTransform();
        default:
            return {};
    }
}

void ExtractHandAttachOffsets(
    HandAttachMode mode,
    const vr::HmdMatrix34_t& device_to_overlay,
    float& offset_x,
    float& offset_y,
    float& offset_z) noexcept {
    const auto base = HandAttachBaseTransform(mode);
    offset_x = device_to_overlay.m[0][3] - base.m[0][3];
    offset_y = device_to_overlay.m[1][3] - base.m[1][3];
    offset_z = device_to_overlay.m[2][3] - base.m[2][3];
}

void ExtractHeadAnchoredOffsets(
    const vr::HmdMatrix34_t& hmd_world,
    const vr::HmdMatrix34_t& overlay_world,
    float& pos_x,
    float& pos_y,
    float& pos_z) noexcept {
    float overlay_x = 0.0f;
    float overlay_y = 0.0f;
    float overlay_z = 0.0f;
    ExtractTranslation(overlay_world, overlay_x, overlay_y, overlay_z);

    const float delta_x = overlay_x - hmd_world.m[0][3];
    const float delta_y = overlay_y - hmd_world.m[1][3];
    const float delta_z = overlay_z - hmd_world.m[2][3];

    const float forward_x = -hmd_world.m[0][2];
    const float forward_y = -hmd_world.m[1][2];
    const float forward_z = -hmd_world.m[2][2];
    const float right_x = hmd_world.m[0][0];
    const float right_y = hmd_world.m[1][0];
    const float right_z = hmd_world.m[2][0];
    const float up_x = hmd_world.m[0][1];
    const float up_y = hmd_world.m[1][1];
    const float up_z = hmd_world.m[2][1];

    const float distance = std::max(
        0.1f,
        delta_x * forward_x + delta_y * forward_y + delta_z * forward_z);
    pos_x = delta_x * right_x + delta_y * right_y + delta_z * right_z;
    pos_y = delta_x * up_x + delta_y * up_y + delta_z * up_z;
    pos_z = -distance;
}

vr::HmdMatrix34_t ComputeAttachRelativeTransform(
    const vr::HmdMatrix34_t& anchor_world,
    const vr::HmdMatrix34_t& overlay_world) noexcept {
    return Multiply34(InvertRigidTransform(anchor_world), overlay_world);
}

}  // namespace vro