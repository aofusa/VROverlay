#include "OpenVRBridge/OverlayInputHandler.h"
#include "Config/OverlayAttach.h"
#include "OpenVRBridge/TransformMath.h"
#include "include/ConsoleLog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace vro {
namespace {

constexpr float kWristHudTextureAspect = 512.0f / 256.0f;
constexpr float kGripPressThreshold = 0.04f;
constexpr float kGripReleaseThreshold = 0.02f;
constexpr float kGripGrabBeginThreshold = 0.05f;
constexpr float kGripResizeThreshold = 0.45f;
constexpr float kTriggerPressThreshold = 0.35f;
constexpr float kTriggerGrabBeginBlockThreshold = 0.12f;
constexpr float kStickDeadzone = 0.12f;
constexpr float kGrabDepthSpeed = 0.006f;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Vec3 AxisX(const vr::HmdMatrix34_t& m) noexcept {
    return {m.m[0][0], m.m[1][0], m.m[2][0]};
}

Vec3 AxisY(const vr::HmdMatrix34_t& m) noexcept {
    return {m.m[0][1], m.m[1][1], m.m[2][1]};
}

Vec3 AxisZ(const vr::HmdMatrix34_t& m) noexcept {
    return {m.m[0][2], m.m[1][2], m.m[2][2]};
}

Vec3 Origin(const vr::HmdMatrix34_t& m) noexcept {
    return {m.m[0][3], m.m[1][3], m.m[2][3]};
}

Vec3 Add(Vec3 a, Vec3 b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 Sub(Vec3 a, Vec3 b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 Scale(Vec3 v, float s) noexcept {
    return {v.x * s, v.y * s, v.z * s};
}

float Dot(Vec3 a, Vec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float Length(Vec3 v) noexcept {
    return std::sqrt(Dot(v, v));
}

Vec3 Normalize(Vec3 v) noexcept {
    const float len = Length(v);
    if (len < 1e-6f) {
        return {};
    }
    return Scale(v, 1.0f / len);
}

bool TryOpenVrRaycast(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t wrist_handle,
    const vr::TrackedDevicePose_t& pose,
    HudPointerSample& out) noexcept {
    const auto& m = pose.mDeviceToAbsoluteTracking;
    const Vec3 forward = Normalize(Scale(AxisZ(m), -1.0f));
    if (Length(forward) < 1e-4f) {
        return false;
    }

    vr::VROverlayIntersectionParams_t params{};
    params.vSource = {m.m[0][3], m.m[1][3], m.m[2][3]};
    params.vDirection = {forward.x, forward.y, forward.z};
    params.eOrigin = vr::TrackingUniverseStanding;

    vr::VROverlayIntersectionResults_t results{};
    if (!overlay->ComputeOverlayIntersection(wrist_handle, &params, &results)) {
        return false;
    }

    out.valid = true;
    out.u = results.vUVs.v[0];
    out.v = results.vUVs.v[1];
    return true;
}

bool ResolveOverlayWorld(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t overlay_handle,
    const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& poses,
    vr::HmdMatrix34_t& out_world) noexcept {
    vr::VROverlayTransformType transform_type = vr::VROverlayTransform_Invalid;
    const bool has_transform_type =
        overlay->GetOverlayTransformType(overlay_handle, &transform_type) == vr::VROverlayError_None;

    if (has_transform_type && transform_type == vr::VROverlayTransform_Absolute) {
        vr::ETrackingUniverseOrigin origin = vr::TrackingUniverseStanding;
        return overlay->GetOverlayTransformAbsolute(overlay_handle, &origin, &out_world) ==
               vr::VROverlayError_None;
    }

    vr::TrackedDeviceIndex_t tracked_device = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t device_to_overlay{};
    if (overlay->GetOverlayTransformTrackedDeviceRelative(
            overlay_handle, &tracked_device, &device_to_overlay) != vr::VROverlayError_None ||
        tracked_device == vr::k_unTrackedDeviceIndexInvalid ||
        !poses[tracked_device].bPoseIsValid) {
        return false;
    }
    out_world = Multiply34(poses[tracked_device].mDeviceToAbsoluteTracking, device_to_overlay);
    return true;
}

bool TryManualRaycast(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t overlay_handle,
    const vr::TrackedDevicePose_t& ray_pose,
    float overlay_aspect,
    const vr::HmdMatrix34_t& overlay_world,
    HudPointerSample& out) noexcept {
    float width_meters = 0.18f;
    overlay->GetOverlayWidthInMeters(overlay_handle, &width_meters);
    const float height_meters = width_meters / overlay_aspect;

    const Vec3 origin = Origin(overlay_world);
    const Vec3 axis_x = Normalize(AxisX(overlay_world));
    const Vec3 axis_y = Normalize(AxisY(overlay_world));
    const Vec3 normal = Normalize(Scale(AxisZ(overlay_world), -1.0f));

    const auto& m = ray_pose.mDeviceToAbsoluteTracking;
    const Vec3 ray_origin = {m.m[0][3], m.m[1][3], m.m[2][3]};
    const Vec3 ray_dir = Normalize(Scale(AxisZ(m), -1.0f));
    if (Length(ray_dir) < 1e-4f) {
        return false;
    }

    const float denom = Dot(ray_dir, normal);
    if (std::abs(denom) < 1e-4f) {
        return false;
    }

    const float t = Dot(Sub(origin, ray_origin), normal) / denom;
    if (t < 0.0f || t > 3.0f) {
        return false;
    }

    const Vec3 hit = Add(ray_origin, Scale(ray_dir, t));
    const Vec3 local = Sub(hit, origin);
    const float local_x = Dot(local, axis_x);
    const float local_y = Dot(local, axis_y);

    const float u = (local_x / width_meters) + 0.5f;
    const float v = (local_y / height_meters) + 0.5f;
    if (u < -0.05f || u > 1.05f || v < -0.05f || v > 1.05f) {
        return false;
    }

    out.valid = true;
    out.u = std::clamp(u, 0.0f, 1.0f);
    out.v = std::clamp(v, 0.0f, 1.0f);
    return true;
}

bool TryManualHudRaycast(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t wrist_handle,
    const vr::TrackedDevicePose_t& ray_pose,
    const vr::TrackedDevicePose_t& attach_pose,
    HudPointerSample& out) noexcept {
    vr::TrackedDeviceIndex_t tracked_device = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t device_to_overlay{};
    if (overlay->GetOverlayTransformTrackedDeviceRelative(
            wrist_handle, &tracked_device, &device_to_overlay) != vr::VROverlayError_None) {
        return false;
    }

    const vr::HmdMatrix34_t overlay_world =
        Multiply34(attach_pose.mDeviceToAbsoluteTracking, device_to_overlay);
    return TryManualRaycast(
        overlay, wrist_handle, ray_pose, kWristHudTextureAspect, overlay_world, out);
}

bool RaycastHudFromPose(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t wrist_handle,
    const vr::TrackedDevicePose_t& ray_pose,
    const vr::TrackedDevicePose_t& attach_pose,
    HudPointerSample& out) noexcept {
    if (TryOpenVrRaycast(overlay, wrist_handle, ray_pose, out) ||
        TryManualHudRaycast(overlay, wrist_handle, ray_pose, attach_pose, out)) {
        out.v = 1.0f - out.v;
        return true;
    }
    return false;
}

bool RaycastFromPose(
    vr::IVROverlay* overlay,
    vr::VROverlayHandle_t overlay_handle,
    const vr::TrackedDevicePose_t& ray_pose,
    float overlay_aspect,
    const std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount>& poses,
    HudPointerSample& out) noexcept {
    HudPointerSample openvr_sample{};
    if (TryOpenVrRaycast(overlay, overlay_handle, ray_pose, openvr_sample)) {
        openvr_sample.v = 1.0f - openvr_sample.v;
        if (openvr_sample.u >= -0.05f && openvr_sample.u <= 1.05f && openvr_sample.v >= -0.05f &&
            openvr_sample.v <= 1.05f) {
            out = openvr_sample;
            return true;
        }
    }

    vr::HmdMatrix34_t overlay_world{};
    if (!ResolveOverlayWorld(overlay, overlay_handle, poses, overlay_world)) {
        return false;
    }
    if (TryManualRaycast(overlay, overlay_handle, ray_pose, overlay_aspect, overlay_world, out)) {
        out.v = 1.0f - out.v;
        return true;
    }
    return false;
}

}  // namespace

ControllerPoseSample ExtractPosition(const vr::TrackedDevicePose_t& pose) noexcept {
    ControllerPoseSample sample{};
    if (!pose.bPoseIsValid) {
        return sample;
    }
    sample.valid = true;
    sample.x = pose.mDeviceToAbsoluteTracking.m[0][3];
    sample.y = pose.mDeviceToAbsoluteTracking.m[1][3];
    sample.z = pose.mDeviceToAbsoluteTracking.m[2][3];
    return sample;
}

ControllerPoseSample ComputeDelta(
    const ControllerPoseSample& previous,
    const ControllerPoseSample& current) noexcept {
    ControllerPoseSample delta{};
    if (!previous.valid || !current.valid) {
        return delta;
    }
    delta.valid = true;
    delta.x = current.x - previous.x;
    delta.y = current.y - previous.y;
    delta.z = current.z - previous.z;
    return delta;
}

float OverlayInputHandler::ApplyStickDeadzone(float value) noexcept {
    if (std::fabs(value) < kStickDeadzone) {
        return 0.0f;
    }
    const float sign = value < 0.0f ? -1.0f : 1.0f;
    return sign * (std::fabs(value) - kStickDeadzone) / (1.0f - kStickDeadzone);
}

bool OverlayInputHandler::GripEngaged(float grip_value, bool was_engaged) noexcept {
    return was_engaged ? grip_value >= kGripReleaseThreshold : grip_value >= kGripPressThreshold;
}

bool OverlayInputHandler::DesktopGrabBeginEligible(
    bool grip_edge,
    float grip_value,
    bool trigger_pressed,
    float trigger_value) noexcept {
    return grip_edge &&
           grip_value >= kGripGrabBeginThreshold &&
           !trigger_pressed &&
           trigger_value < kTriggerGrabBeginBlockThreshold;
}

bool OverlayInputHandler::DesktopInteractionAllows(
    uint32_t device,
    uint32_t owner_device,
    bool passive_mouse_follow) noexcept {
    if (owner_device == vr::k_unTrackedDeviceIndexInvalid || owner_device == device) {
        return true;
    }
    return passive_mouse_follow;
}

int OverlayInputHandler::AxisIndexFromTypes(
    const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types,
    vr::EVRControllerAxisType axis_type) noexcept {
    for (uint32_t axis = 0; axis < vr::k_unControllerStateAxisCount; ++axis) {
        if (axis_types[axis] == axis_type) {
            return static_cast<int>(axis);
        }
    }
    return -1;
}

int OverlayInputHandler::JoystickAxisIndexFromTypes(
    const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types) noexcept {
    return AxisIndexFromTypes(axis_types, vr::k_eControllerAxis_Joystick);
}

int OverlayInputHandler::TriggerAxisIndexFromTypes(
    const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types) noexcept {
    return AxisIndexFromTypes(axis_types, vr::k_eControllerAxis_Trigger);
}

bool ControllerTypeHasThumbstick(const char* controller_type) noexcept {
    if (controller_type == nullptr || controller_type[0] == '\0') {
        return false;
    }
    static constexpr const char* kThumbstickControllers[] = {
        "knuckles",
        "knuckles_ev1",
        "oculus_touch",
        "holographic_controller",
        "vive_cosmos_controller",
        "pico_controller",
        "khr_controller",
    };
    for (const char* known : kThumbstickControllers) {
        if (std::strcmp(controller_type, known) == 0) {
            return true;
        }
    }
    return false;
}

bool ControllerUsesTrackPadSlotForThumbstick(const char* controller_type) noexcept {
    if (controller_type == nullptr || controller_type[0] == '\0') {
        return false;
    }
    return std::strcmp(controller_type, "knuckles") == 0 ||
           std::strcmp(controller_type, "knuckles_ev1") == 0;
}

bool AxisTypesLookReady(
    const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types) noexcept {
    for (const int32_t axis_type : axis_types) {
        if (axis_type != vr::k_eControllerAxis_None) {
            return true;
        }
    }
    return false;
}

int OverlayInputHandler::ResolveJoystickAxisIndex(
    const std::array<int32_t, vr::k_unControllerStateAxisCount>& axis_types,
    const char* controller_type) noexcept {
    const int joystick_axis = JoystickAxisIndexFromTypes(axis_types);
    if (joystick_axis >= 0) {
        return joystick_axis;
    }
    if (!ControllerTypeHasThumbstick(controller_type)) {
        return -1;
    }
    if (ControllerUsesTrackPadSlotForThumbstick(controller_type)) {
        const int trackpad_axis = AxisIndexFromTypes(axis_types, vr::k_eControllerAxis_TrackPad);
        if (trackpad_axis >= 0) {
            return trackpad_axis;
        }
    }
    if (axis_types[0] != vr::k_eControllerAxis_Trigger &&
        axis_types[0] != vr::k_eControllerAxis_None) {
        return 0;
    }
    return -1;
}

int TriggerAxisFallback(const char* controller_type) noexcept {
    if (ControllerTypeHasThumbstick(controller_type) ||
        (controller_type != nullptr && std::strcmp(controller_type, "vive_controller") == 0)) {
        return 1;
    }
    return 0;
}

struct LegacyControllerAxisLayout {
    int joystick = -1;
    int trigger = -1;
    bool joystick_on_trackpad_slot = false;
    bool resolved = false;
    bool logged = false;
};

LegacyControllerAxisLayout& AxisLayoutForDevice(uint32_t device_index) noexcept {
    static std::array<LegacyControllerAxisLayout, vr::k_unMaxTrackedDeviceCount> layouts{};
    return layouts[device_index];
}

const LegacyControllerAxisLayout& ResolveLegacyControllerAxisLayout(
    uint32_t device_index) noexcept {
    static const LegacyControllerAxisLayout kEmpty{};
    if (device_index >= vr::k_unMaxTrackedDeviceCount) {
        return kEmpty;
    }

    auto& layout = AxisLayoutForDevice(device_index);
    if (layout.resolved) {
        return layout;
    }

    auto* system = vr::VRSystem();
    if (!system || device_index == vr::k_unTrackedDeviceIndexInvalid ||
        !system->IsTrackedDeviceConnected(device_index)) {
        return kEmpty;
    }

    std::array<int32_t, vr::k_unControllerStateAxisCount> axis_types{};
    for (uint32_t axis = 0; axis < vr::k_unControllerStateAxisCount; ++axis) {
        axis_types[axis] = system->GetInt32TrackedDeviceProperty(
            device_index,
            static_cast<vr::ETrackedDeviceProperty>(
                static_cast<int>(vr::Prop_Axis0Type_Int32) + static_cast<int>(axis)),
            nullptr);
    }

    char controller_type[128]{};
    const uint32_t type_len = system->GetStringTrackedDeviceProperty(
        device_index,
        vr::Prop_ControllerType_String,
        controller_type,
        sizeof(controller_type));
    const char* type_ptr = type_len > 0 ? controller_type : "";
    if (!AxisTypesLookReady(axis_types) && type_ptr[0] == '\0') {
        return kEmpty;
    }

    layout.joystick = OverlayInputHandler::ResolveJoystickAxisIndex(axis_types, type_ptr);
    layout.joystick_on_trackpad_slot =
        layout.joystick >= 0 &&
        static_cast<uint32_t>(layout.joystick) < vr::k_unControllerStateAxisCount &&
        axis_types[layout.joystick] == vr::k_eControllerAxis_TrackPad;

    layout.trigger = OverlayInputHandler::TriggerAxisIndexFromTypes(axis_types);
    if (layout.trigger < 0) {
        layout.trigger = TriggerAxisFallback(type_ptr);
    }

    layout.resolved = true;
    if (!layout.logged) {
        layout.logged = true;
        log::Info(
            "OpenVR: controller %u type=%s joystick_axis=%d trigger_axis=%d "
            "axis_types=[%d,%d,%d,%d,%d]",
            device_index,
            type_ptr[0] != '\0' ? type_ptr : "unknown",
            layout.joystick,
            layout.trigger,
            axis_types[0],
            axis_types[1],
            axis_types[2],
            axis_types[3],
            axis_types[4]);
    }
    return layout;
}

float OverlayInputHandler::ReadJoystickAxisY(
    const vr::VRControllerState_t& state,
    int joystick_axis,
    bool joystick_on_trackpad_slot) noexcept {
    if (joystick_axis < 0) {
        return 0.0f;
    }
    const float axis_y = state.rAxis[joystick_axis].y;
    if (IsDigitalStickInput(state, joystick_on_trackpad_slot) &&
        std::fabs(axis_y) < kStickDeadzone) {
        return 0.0f;
    }
    return axis_y;
}

bool OverlayInputHandler::DesktopGrabResizeArmed(
    bool trigger_pressed,
    float grip_value,
    float stick_y) noexcept {
    return trigger_pressed &&
           grip_value >= kGripResizeThreshold &&
           std::fabs(stick_y) < 1e-4f;
}

bool OverlayInputHandler::IsDigitalStickInput(
    const vr::VRControllerState_t& state,
    bool joystick_on_trackpad_slot) noexcept {
    const uint64_t digital_pressed =
        vr::ButtonMaskFromId(vr::k_EButton_DPad_Left) |
        vr::ButtonMaskFromId(vr::k_EButton_DPad_Up) |
        vr::ButtonMaskFromId(vr::k_EButton_DPad_Right) |
        vr::ButtonMaskFromId(vr::k_EButton_DPad_Down) |
        vr::ButtonMaskFromId(vr::k_EButton_IndexController_JoyStick);
    if ((state.ulButtonPressed & digital_pressed) != 0) {
        return true;
    }
    if (joystick_on_trackpad_slot &&
        (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Touchpad)) != 0) {
        return true;
    }
    return false;
}

float ReadJoystickY(
    const LegacyControllerAxisLayout& layout,
    const vr::VRControllerState_t& state) noexcept {
    return OverlayInputHandler::ReadJoystickAxisY(
        state,
        layout.joystick,
        layout.joystick_on_trackpad_slot);
}

float ReadTriggerValue(
    const LegacyControllerAxisLayout& layout,
    const vr::VRControllerState_t& state) noexcept {
    if (layout.trigger < 0) {
        return 0.0f;
    }
    return state.rAxis[layout.trigger].x;
}

float ReadGripValue(const vr::VRControllerState_t& state) noexcept {
    const float axis_grip = state.rAxis[1].x;
    const bool grip_button =
        (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
    return std::max(axis_grip, grip_button ? 1.0f : 0.0f);
}

void OverlayInputHandler::Reset() noexcept {
    left_grip_engaged_ = false;
    right_grip_engaged_ = false;
    left_grip_was_pressed_ = false;
    right_grip_was_pressed_ = false;
}

bool OverlayInputHandler::PollController(
    uint32_t device_index,
    ControllerInputSample& out) const noexcept {
    if (!vr::VRSystem() || device_index == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
    }
    if (!vr::VRSystem()->IsTrackedDeviceConnected(device_index)) {
        return false;
    }

    vr::VRControllerState_t state{};
    if (!vr::VRSystem()->GetControllerState(device_index, &state, sizeof(state))) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);

    const auto& axis_layout = ResolveLegacyControllerAxisLayout(device_index);
    out.trigger_value = ReadTriggerValue(axis_layout, state);
    out.grip_value = ReadGripValue(state);
    out.joystick_y = ReadJoystickY(axis_layout, state);
    out.trigger_pressed =
        out.trigger_value >= kTriggerPressThreshold ||
        (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0;
    out.grip_pressed = out.grip_value >= kGripPressThreshold;
    const auto& device_pose = poses[device_index];
    out.pose = ExtractPosition(device_pose);
    out.pose_valid = out.pose.valid && device_pose.bPoseIsValid;
    if (out.pose_valid) {
        out.pose_matrix = device_pose.mDeviceToAbsoluteTracking;
    }
    return true;
}

bool OverlayInputHandler::RaycastHudPointer(
    vr::VROverlayHandle_t wrist_handle,
    uint32_t device_index,
    HudPointerSample& out) const noexcept {
    out = {};
    uint32_t ignored = vr::k_unTrackedDeviceIndexInvalid;
    return RaycastHudPointerBest(wrist_handle, device_index, device_index, out, ignored) &&
           ignored == device_index;
}

bool OverlayInputHandler::RaycastOverlayPointer(
    vr::VROverlayHandle_t overlay_handle,
    float overlay_aspect,
    uint32_t device_index,
    HudPointerSample& out) const noexcept {
    out = {};
    if (!vr::VROverlay() || overlay_handle == vr::k_ulOverlayHandleInvalid || overlay_aspect <= 0.0f ||
        device_index == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
    if (!poses[device_index].bPoseIsValid) {
        return false;
    }

    return RaycastFromPose(
        vr::VROverlay(),
        overlay_handle,
        poses[device_index],
        overlay_aspect,
        poses,
        out);
}

bool OverlayInputHandler::RaycastOverlayPointerBest(
    vr::VROverlayHandle_t overlay_handle,
    float overlay_aspect,
    uint32_t left_device,
    uint32_t right_device,
    HudPointerSample& out,
    uint32_t& out_device) const noexcept {
    out = {};
    out_device = vr::k_unTrackedDeviceIndexInvalid;
    const uint32_t candidates[2] = {right_device, left_device};
    for (const uint32_t device : candidates) {
        HudPointerSample sample{};
        if (RaycastOverlayPointer(overlay_handle, overlay_aspect, device, sample)) {
            out = sample;
            out_device = device;
            return true;
        }
    }
    return false;
}

bool OverlayInputHandler::RaycastHudPointerBest(
    vr::VROverlayHandle_t wrist_handle,
    uint32_t left_device,
    uint32_t right_device,
    HudPointerSample& out,
    uint32_t& out_device) const noexcept {
    out = {};
    out_device = vr::k_unTrackedDeviceIndexInvalid;
    if (!vr::VROverlay() || wrist_handle == vr::k_ulOverlayHandleInvalid) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);

    vr::TrackedDeviceIndex_t attach_device = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t ignored_transform{};
    vr::VROverlay()->GetOverlayTransformTrackedDeviceRelative(
        wrist_handle, &attach_device, &ignored_transform);
    if (attach_device == vr::k_unTrackedDeviceIndexInvalid ||
        !poses[attach_device].bPoseIsValid) {
        return false;
    }
    const auto& attach_pose = poses[attach_device];

    const uint32_t candidates[2] = {right_device, left_device};
    auto* overlay = vr::VROverlay();
    for (const uint32_t device : candidates) {
        if (device == vr::k_unTrackedDeviceIndexInvalid || !poses[device].bPoseIsValid) {
            continue;
        }
        HudPointerSample sample{};
        if (RaycastHudFromPose(overlay, wrist_handle, poses[device], attach_pose, sample)) {
            out = sample;
            out_device = device;
            return true;
        }
    }
    return false;
}

DesktopGrabUpdate OverlayInputHandler::UpdateDesktopGrab(
    OverlayController& controller,
    size_t overlay_index,
    uint32_t left_device,
    uint32_t right_device,
    bool skip_left_grab_begin,
    bool left_pointer_valid,
    bool right_pointer_valid,
    uint32_t interaction_owner_device,
    bool passive_mouse_follow) noexcept {
    DesktopGrabUpdate update{};
    if (overlay_index >= controller.Count()) {
        return update;
    }

    vro::ControllerInputSample left_sample{};
    vro::ControllerInputSample right_sample{};
    const bool left_ok = PollController(left_device, left_sample);
    const bool right_ok = PollController(right_device, right_sample);

    const bool prev_left_grip_engaged = left_grip_engaged_;
    const bool prev_right_grip_engaged = right_grip_engaged_;
    const bool left_grip_engaged =
        left_ok && GripEngaged(left_sample.grip_value, prev_left_grip_engaged);
    const bool right_grip_engaged =
        right_ok && GripEngaged(right_sample.grip_value, prev_right_grip_engaged);
    left_grip_engaged_ = left_grip_engaged;
    right_grip_engaged_ = right_grip_engaged;

    auto& state = controller.MutableState(overlay_index);

    if (state.grab_active) {
        vro::ControllerInputSample active_sample{};
        const bool active_ok = PollController(state.grab_device, active_sample);
        const bool was_active_grip_engaged =
            state.grab_device == left_device
                ? prev_left_grip_engaged
                : state.grab_device == right_device
                    ? prev_right_grip_engaged
                    : true;
        const bool active_grip_engaged =
            active_ok && GripEngaged(active_sample.grip_value, was_active_grip_engaged);
        if (!active_ok || !active_grip_engaged) {
            GrabReleaseContext release{};
            vr::HmdMatrix34_t attach_pose{};
            vr::HmdMatrix34_t hmd_pose{};

            if (HandAttachUsesLeftController(state.attach) ||
                HandAttachUsesRightController(state.attach)) {
                const uint32_t attach_device = HandAttachUsesLeftController(state.attach)
                    ? left_device
                    : right_device;
                ControllerInputSample attach_sample{};
                if (PollController(attach_device, attach_sample) && attach_sample.pose_valid) {
                    attach_pose = attach_sample.pose_matrix;
                    release.attach_controller_world = &attach_pose;
                }
            } else if (HandAttachIsHeadAnchored(state.attach)) {
                std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
                vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
                    vr::TrackingUniverseStanding,
                    0.0f,
                    poses.data(),
                    vr::k_unMaxTrackedDeviceCount);
                if (poses[vr::k_unTrackedDeviceIndex_Hmd].bPoseIsValid) {
                    hmd_pose = poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
                    release.hmd_world = &hmd_pose;
                }
            }

            controller.EndGrab(overlay_index, release);
            update.action = DesktopGrabAction::Ended;
        } else if (active_sample.pose_valid) {
            const float width_before = controller.State(overlay_index).width_meters;
            float right_stick_y = 0.0f;
            if (right_device != vr::k_unTrackedDeviceIndexInvalid) {
                ControllerInputSample right_stick_sample{};
                if (PollController(right_device, right_stick_sample)) {
                    right_stick_y = ApplyStickDeadzone(right_stick_sample.joystick_y);
                }
            }
            const bool resize_armed = DesktopGrabResizeArmed(
                active_sample.trigger_pressed,
                active_sample.grip_value,
                right_stick_y);
            if (resize_armed) {
                controller.UpdateGrabResize(
                    overlay_index,
                    active_sample.pose_matrix,
                    true);
            } else {
                controller.UpdateGrabResize(
                    overlay_index,
                    active_sample.pose_matrix,
                    false);
                controller.UpdateGrabTransform(overlay_index, active_sample.pose_matrix);

                if (right_stick_y != 0.0f) {
                    controller.NudgeGrabDepth(
                        overlay_index,
                        -right_stick_y * kGrabDepthSpeed);
                }
            }

            update.action = DesktopGrabAction::Update;
            update.device_index = state.grab_device;
            update.controller_pose = active_sample.pose_matrix;
            update.transform_dirty = true;
            update.width_dirty =
                controller.State(overlay_index).width_meters != width_before;
        }
    } else if (state.visible) {
        const bool right_edge =
            right_ok &&
            right_pointer_valid &&
            DesktopInteractionAllows(
                right_device, interaction_owner_device, passive_mouse_follow) &&
            DesktopGrabBeginEligible(
                right_grip_engaged && !right_grip_was_pressed_,
                right_sample.grip_value,
                right_sample.trigger_pressed,
                right_sample.trigger_value);
        const bool left_edge =
            left_ok &&
            !skip_left_grab_begin &&
            left_pointer_valid &&
            DesktopInteractionAllows(
                left_device, interaction_owner_device, passive_mouse_follow) &&
            DesktopGrabBeginEligible(
                left_grip_engaged && !left_grip_was_pressed_,
                left_sample.grip_value,
                left_sample.trigger_pressed,
                left_sample.trigger_value);

        uint32_t begin_device = vr::k_unTrackedDeviceIndexInvalid;
        const vro::ControllerInputSample* begin_sample = nullptr;
        if (right_edge) {
            begin_device = right_device;
            begin_sample = &right_sample;
        } else if (left_edge) {
            begin_device = left_device;
            begin_sample = &left_sample;
        }

        if (begin_device != vr::k_unTrackedDeviceIndexInvalid && begin_sample != nullptr &&
            begin_sample->pose_valid) {
            update.action = DesktopGrabAction::Begin;
            update.device_index = begin_device;
            update.controller_pose = begin_sample->pose_matrix;
        }
    }

    left_grip_was_pressed_ = left_grip_engaged;
    right_grip_was_pressed_ = right_grip_engaged;
    return update;
}

}  // namespace vro