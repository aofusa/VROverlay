#include "OpenVRBridge/ControllerHandTelemetry.h"
#include "OpenVRBridge/OverlayInputHandler.h"
#include "include/ConsoleLog.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace vro {
namespace {

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), size, nullptr, nullptr);
    return out;
}

int PercentFromUnit(float value) noexcept {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    return static_cast<int>(clamped * 100.0f + 0.5f);
}

void AppendFingerCurlField(
    std::wstring& line,
    wchar_t label,
    float curl) {
    wchar_t part[8]{};
    std::swprintf(part, 8, L" %c%02d", label, PercentFromUnit(curl));
    line += part;
}

}  // namespace

void ControllerHandTelemetry::TryInitializeFromExeDirectory() noexcept {
    if (initialized_) {
        return;
    }
    initialized_ = true;

    if (!vr::VR_IsRuntimeInstalled() || !vr::VRInput()) {
        return;
    }

    wchar_t exe_path[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exe_path, MAX_PATH) == 0) {
        return;
    }
    std::wstring manifest_path = exe_path;
    const size_t slash = manifest_path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return;
    }
    manifest_path.resize(slash + 1);
    manifest_path += L"openvr\\VROverlay_actions.json";

    const std::string manifest_utf8 = WideToUtf8(manifest_path);
    if (manifest_utf8.empty()) {
        return;
    }

    const vr::EVRInputError manifest_err =
        vr::VRInput()->SetActionManifestPath(manifest_utf8.c_str());
    if (manifest_err != vr::VRInputError_None) {
        log::Warn("OpenVR: SetActionManifestPath failed (%d)", static_cast<int>(manifest_err));
        return;
    }

    vr::EVRInputError set_err = vr::VRInput()->GetActionSetHandle(
        "/actions/vroverlay", &action_set_);
    vr::EVRInputError left_err = vr::VRInput()->GetActionHandle(
        "/actions/vroverlay/in/SkeletonLeftHand", &skeleton_left_action_);
    vr::EVRInputError right_err = vr::VRInput()->GetActionHandle(
        "/actions/vroverlay/in/SkeletonRightHand", &skeleton_right_action_);
    if (set_err != vr::VRInputError_None || left_err != vr::VRInputError_None ||
        right_err != vr::VRInputError_None) {
        log::Warn("OpenVR: skeletal action handles unavailable");
        return;
    }

    available_ = true;
    log::Info("OpenVR: controller finger telemetry enabled");
}

void ControllerHandTelemetry::Update() noexcept {
    if (!available_ || !vr::VRInput()) {
        return;
    }

    vr::VRActiveActionSet_t active_set{};
    active_set.ulActionSet = action_set_;
    active_set.ulRestrictedToDevice = vr::k_ulInvalidInputValueHandle;
    active_set.nPriority = vr::k_nActionSetOverlayGlobalPriorityMin;
    static_cast<void>(vr::VRInput()->UpdateActionState(
        &active_set, sizeof(active_set), 1));
}

bool ControllerHandTelemetry::IsIndexController(uint32_t device_index) noexcept {
    if (!vr::VRSystem() || device_index == vr::k_unTrackedDeviceIndexInvalid ||
        !vr::VRSystem()->IsTrackedDeviceConnected(device_index)) {
        return false;
    }

    char controller_type[128]{};
    const uint32_t type_len = vr::VRSystem()->GetStringTrackedDeviceProperty(
        device_index,
        vr::Prop_ControllerType_String,
        controller_type,
        sizeof(controller_type));
    if (type_len == 0) {
        return false;
    }
    return std::strcmp(controller_type, "knuckles") == 0 ||
           std::strcmp(controller_type, "knuckles_ev1") == 0;
}

bool ControllerHandTelemetry::ReadFingerCurl(
    bool left_hand,
    std::array<float, 5>& out_curl) const noexcept {
    if (!available_ || !vr::VRInput()) {
        return false;
    }

    const vr::VRActionHandle_t action =
        left_hand ? skeleton_left_action_ : skeleton_right_action_;
    vr::InputSkeletalActionData_t skeletal_data{};
    if (vr::VRInput()->GetSkeletalActionData(
            action, &skeletal_data, sizeof(skeletal_data)) != vr::VRInputError_None ||
        !skeletal_data.bActive) {
        return false;
    }

    vr::VRSkeletalSummaryData_t summary{};
    if (vr::VRInput()->GetSkeletalSummaryData(
            action,
            vr::VRSummaryType_FromDevice,
            &summary) != vr::VRInputError_None) {
        return false;
    }

    for (size_t finger = 0; finger < out_curl.size(); ++finger) {
        out_curl[finger] = summary.flFingerCurl[finger];
    }
    return true;
}

ControllerHudTelemetry ControllerHandTelemetry::Poll(
    uint32_t left_device,
    uint32_t right_device,
    OverlayInputHandler& input) const noexcept {
    ControllerHudTelemetry telemetry{};

    ControllerInputSample left_sample{};
    if (left_device != vr::k_unTrackedDeviceIndexInvalid &&
        input.PollController(left_device, left_sample)) {
        telemetry.left.connected = true;
        telemetry.left.grip_value = left_sample.grip_value;
        if (IsIndexController(left_device) &&
            ReadFingerCurl(true, telemetry.left.finger_curl)) {
            telemetry.left.index_fingers_valid = true;
        }
    }

    ControllerInputSample right_sample{};
    if (right_device != vr::k_unTrackedDeviceIndexInvalid &&
        input.PollController(right_device, right_sample)) {
        telemetry.right.connected = true;
        telemetry.right.grip_value = right_sample.grip_value;
        if (IsIndexController(right_device) &&
            ReadFingerCurl(false, telemetry.right.finger_curl)) {
            telemetry.right.index_fingers_valid = true;
        }
    }

    return telemetry;
}

std::wstring FormatControllerHandHudLine(
    wchar_t side_label,
    const ControllerHandHudSample& sample) noexcept {
    if (!sample.connected) {
        wchar_t line[24]{};
        std::swprintf(line, 24, L"%c GRP --", side_label);
        return line;
    }

    wchar_t line[64]{};
    std::swprintf(
        line,
        64,
        L"%c GRP %02d",
        side_label,
        PercentFromUnit(sample.grip_value));
    std::wstring text = line;

    if (sample.index_fingers_valid) {
        AppendFingerCurlField(text, L'T', sample.finger_curl[vr::VRFinger_Thumb]);
        AppendFingerCurlField(text, L'I', sample.finger_curl[vr::VRFinger_Index]);
        AppendFingerCurlField(text, L'M', sample.finger_curl[vr::VRFinger_Middle]);
        AppendFingerCurlField(text, L'R', sample.finger_curl[vr::VRFinger_Ring]);
        AppendFingerCurlField(text, L'P', sample.finger_curl[vr::VRFinger_Pinky]);
    }

    return text;
}

}  // namespace vro