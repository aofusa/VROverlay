#include "OpenVRBridge/VROverlayManager.h"
#include "OpenVRBridge/ControllerLookup.h"
#include "include/ConsoleLog.h"
#include "include/ThreadAffinity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace vro {
namespace {

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), size, nullptr, nullptr);
    return out;
}

float OverlayForwardDistance(const OverlayConfig& cfg) {
    const float configured = std::abs(cfg.pos_z);
    return configured > 0.1f ? configured : 1.5f;
}

void LogOverlayError(const char* action, vr::EVROverlayError err) {
    if (err == vr::VROverlayError_None) {
        return;
    }
    const char* name = vr::VROverlay() ? vr::VROverlay()->GetOverlayErrorNameFromEnum(err) : "unknown";
    log::Warn("OpenVR %s failed: %s (%d)", action, name ? name : "unknown", static_cast<int>(err));
}

}  // namespace

VROverlayManager::VROverlayManager(D3D12Device& device) : device_(device) {
    wrist_transform_ = MakeLeftWristTransform();
}

VROverlayManager::~VROverlayManager() {
    Shutdown();
}

bool VROverlayManager::Initialize() {
    if (!vr::VR_IsHmdPresent()) {
        log::Warn("OpenVR: HMD not present; VR overlays disabled");
        available_ = false;
        return false;
    }
    if (!vr::VR_IsRuntimeInstalled()) {
        log::Warn("OpenVR: runtime not installed; VR overlays disabled");
        available_ = false;
        return false;
    }
    vr::EVRInitError err = vr::VRInitError_None;
    vr::VR_Init(&err, vr::VRApplication_Overlay);
    if (err != vr::VRInitError_None) {
        log::Warn("OpenVR: VR_Init failed (%s)", vr::VR_GetVRInitErrorAsEnglishDescription(err));
        available_ = false;
        return false;
    }
    log::Info("OpenVR initialized");
    available_ = true;
    return true;
}

void VROverlayManager::Shutdown() {
    StopEventThread();
    if (available_) {
        vr::VR_Shutdown();
        available_ = false;
    }
}

bool VROverlayManager::GetHmdPose(vr::TrackedDevicePose_t& out) const {
    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
    const auto& pose = poses[vr::k_unTrackedDeviceIndex_Hmd];
    if (!pose.bPoseIsValid) {
        return false;
    }
    out = pose;
    return true;
}

vr::HmdMatrix34_t VROverlayManager::MakeHeadAnchoredTransform(const OverlayConfig& cfg) const {
    vr::TrackedDevicePose_t hmd_pose{};
    vr::HmdMatrix34_t transform{};
    transform.m[0][0] = 1.0f;
    transform.m[1][1] = 1.0f;
    transform.m[2][2] = 1.0f;

    if (!GetHmdPose(hmd_pose)) {
        transform.m[0][3] = cfg.pos_x;
        transform.m[1][3] = cfg.pos_y;
        transform.m[2][3] = cfg.pos_z;
        return transform;
    }

    const auto& hmd = hmd_pose.mDeviceToAbsoluteTracking;
    transform = hmd;

    const float distance = OverlayForwardDistance(cfg);
    const float forward_x = -hmd.m[0][2];
    const float forward_y = -hmd.m[1][2];
    const float forward_z = -hmd.m[2][2];
    const float right_x = hmd.m[0][0];
    const float right_y = hmd.m[1][0];
    const float right_z = hmd.m[2][0];
    const float up_x = hmd.m[0][1];
    const float up_y = hmd.m[1][1];
    const float up_z = hmd.m[2][1];

    transform.m[0][3] = hmd.m[0][3] + forward_x * distance + right_x * cfg.pos_x + up_x * cfg.pos_y;
    transform.m[1][3] = hmd.m[1][3] + forward_y * distance + right_y * cfg.pos_x + up_y * cfg.pos_y;
    transform.m[2][3] = hmd.m[2][3] + forward_z * distance + right_z * cfg.pos_x + up_z * cfg.pos_y;
    return transform;
}

vr::HmdMatrix34_t VROverlayManager::MakeLeftWristTransform() const {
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

vr::HmdMatrix34_t VROverlayManager::MakeRightHandDorsalTransform() const {
    vr::HmdMatrix34_t hand{};
    hand.m[0][2] = 1.0f;
    hand.m[1][1] = 1.0f;
    hand.m[2][0] = 1.0f;
    hand.m[2][3] = -0.03f;
    return hand;
}

vr::HmdMatrix34_t VROverlayManager::MakeRightHandPalmTransform() const {
    return MakeLeftWristTransform();
}

vr::HmdMatrix34_t VROverlayManager::HandAttachTransform(HandAttachMode mode) const {
    switch (mode) {
        case HandAttachMode::RightDorsal:
            return MakeRightHandDorsalTransform();
        case HandAttachMode::RightPalm:
            return MakeRightHandPalmTransform();
        default:
            return {};
    }
}

bool VROverlayManager::CreateOverlays(const std::vector<OverlayConfig>& configs) {
    if (!available_) {
        return false;
    }
    auto* overlay = vr::VROverlay();
    overlays_.clear();
    overlays_.reserve(configs.size());
    overlay_d3d12_tex_.clear();
    overlay_d3d12_tex_.resize(configs.size());
    overlay_texture_logged_.assign(configs.size(), false);

    for (const auto& cfg : configs) {
        DesktopOverlay ov{.config = cfg};
        const std::string key = "vro.desktop." + std::to_string(overlays_.size());
        const auto display_name = WideToUtf8(cfg.name);
        const auto create_err =
            overlay->CreateOverlay(key.c_str(), display_name.c_str(), &ov.handle);
        if (create_err != vr::VROverlayError_None) {
            LogOverlayError("CreateOverlay", create_err);
            log::WarnW(L"OpenVR: failed to create overlay '%s'", cfg.name.c_str());
            continue;
        }
        overlay->SetOverlayWidthInMeters(ov.handle, cfg.width_meters);
        overlay->SetOverlayAlpha(ov.handle, cfg.opacity);
        if (cfg.hand_attach != HandAttachMode::None) {
            const uint32_t right = FindRightController();
            if (right != vr::k_unTrackedDeviceIndexInvalid) {
                right_controller_ = right;
                const auto transform = HandAttachTransform(cfg.hand_attach);
                overlay->SetOverlayTransformTrackedDeviceRelative(ov.handle, right, &transform);
                log::Info(
                    "OpenVR: overlay '%s' attached to right controller index %u (%s)",
                    WideToUtf8(cfg.name).c_str(),
                    right,
                    cfg.hand_attach == HandAttachMode::RightDorsal ? "dorsal" : "palm");
            } else {
                log::WarnW(
                    L"OpenVR: overlay '%s' waiting for right controller",
                    cfg.name.c_str());
            }
        } else {
            const auto transform = MakeHeadAnchoredTransform(cfg);
            overlay->SetOverlayTransformAbsolute(ov.handle, vr::TrackingUniverseStanding, &transform);
        }
        overlay->ShowOverlay(ov.handle);
        overlays_.push_back(ov);
    }
    return !overlays_.empty();
}

uint32_t VROverlayManager::FindLeftController() const {
    return vrctrl::FindLeftController();
}

uint32_t VROverlayManager::FindRightController() const {
    return vrctrl::FindRightController();
}

bool VROverlayManager::CreateWristHud(const WristHudConfig& config) {
    if (!available_ || !config.enabled) {
        return false;
    }
    auto* overlay = vr::VROverlay();
    const auto create_err =
        overlay->CreateOverlay("vro.wrist.hud", "VROverlay Wrist HUD", &wrist_handle_);
    if (create_err != vr::VROverlayError_None) {
        LogOverlayError("CreateWristHud", create_err);
        return false;
    }
    overlay->SetOverlayWidthInMeters(wrist_handle_, config.width_meters);
    overlay->SetOverlayAlpha(wrist_handle_, 1.0f);
    wrist_visible_ = true;
    overlay->ShowOverlay(wrist_handle_);
    log::Info("Wrist HUD overlay created");
    return true;
}

void VROverlayManager::UpdateTrackingTransforms() {
    if (!available_) {
        return;
    }

    auto* overlay = vr::VROverlay();
    uint32_t right = FindRightController();
    if (right != vr::k_unTrackedDeviceIndexInvalid) {
        if (right != right_controller_) {
            log::Info(
                "OpenVR: right controller tracked (index %u, role-assigned=%s)",
                right,
                vr::VRSystem()->GetControllerRoleForTrackedDeviceIndex(right) ==
                        vr::TrackedControllerRole_RightHand
                    ? "yes"
                    : "fallback");
            right_controller_ = right;
            right_controller_warned_ = false;
        }
    } else if (right_controller_ != vr::k_unTrackedDeviceIndexInvalid &&
               vrctrl::IsConnectedController(right_controller_)) {
        right = right_controller_;
    } else if (!right_controller_warned_) {
        log::Warn("OpenVR: right controller not found; hand-attached overlays pending");
        right_controller_warned_ = true;
        right_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    }

    for (auto& ov : overlays_) {
        if (ov.config.hand_attach != HandAttachMode::None) {
            if (right == vr::k_unTrackedDeviceIndexInvalid) {
                continue;
            }
            if (!vr::VRSystem()->IsTrackedDeviceConnected(right)) {
                continue;
            }
            const auto transform = HandAttachTransform(ov.config.hand_attach);
            const auto err = overlay->SetOverlayTransformTrackedDeviceRelative(
                ov.handle, right, &transform);
            LogOverlayError("SetOverlayTransformTrackedDeviceRelative", err);
            overlay->ShowOverlay(ov.handle);
        } else {
            const auto transform = MakeHeadAnchoredTransform(ov.config);
            overlay->SetOverlayTransformAbsolute(ov.handle, vr::TrackingUniverseStanding, &transform);
        }
    }

    if (wrist_handle_ == vr::k_ulOverlayHandleInvalid) {
        return;
    }

    const uint32_t left = FindLeftController();
    if (left != vr::k_unTrackedDeviceIndexInvalid) {
        if (left != left_controller_) {
            log::Info("OpenVR: left controller tracked (index %u)", left);
            left_controller_ = left;
            left_controller_warned_ = false;
        }
        const auto err = overlay->SetOverlayTransformTrackedDeviceRelative(
            wrist_handle_, left, &wrist_transform_);
        LogOverlayError("SetOverlayTransformTrackedDeviceRelative", err);
    } else if (!left_controller_warned_) {
        log::Warn("OpenVR: left controller not found; wrist HUD transform not updated");
        left_controller_warned_ = true;
        left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    }
}

void VROverlayManager::SetOverlayTexture(size_t index, ID3D12Resource* texture, float opacity) {
    if (!available_ || index >= overlays_.size() || !texture) {
        return;
    }
    if (index >= overlay_d3d12_tex_.size()) {
        overlay_d3d12_tex_.resize(index + 1);
    }
    auto& tex_data = overlay_d3d12_tex_[index];
    tex_data.m_pResource = texture;
    tex_data.m_pCommandQueue = device_.DirectQueue();
    tex_data.m_nNodeMask = 0;
    vr::Texture_t vr_tex{
        .handle = &tex_data,
        .eType = vr::TextureType_DirectX12,
        .eColorSpace = vr::ColorSpace_Auto};
    auto* overlay = vr::VROverlay();
    const auto tex_err = overlay->SetOverlayTexture(overlays_[index].handle, &vr_tex);
    if (tex_err != vr::VROverlayError_None) {
        LogOverlayError("SetOverlayTexture", tex_err);
    } else {
        if (overlay_texture_logged_.size() <= index) {
            overlay_texture_logged_.resize(index + 1, false);
        }
        if (!overlay_texture_logged_[index]) {
            const auto& cfg = overlays_[index].config;
            const char* attach = "head";
            if (cfg.hand_attach == HandAttachMode::RightDorsal) {
                attach = "right-dorsal";
            } else if (cfg.hand_attach == HandAttachMode::RightPalm) {
                attach = "right-palm";
            }
            log::Info(
                "OpenVR: first texture submitted for '%s' (overlay %zu, attach=%s)",
                WideToUtf8(cfg.name).c_str(),
                index,
                attach);
            overlay_texture_logged_[index] = true;
        }
    }
    overlay->SetOverlayAlpha(overlays_[index].handle, opacity);
    overlay->ShowOverlay(overlays_[index].handle);
}

void VROverlayManager::SetOverlayOpacity(size_t index, float alpha) {
    if (!available_ || index >= overlays_.size()) {
        return;
    }
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    overlays_[index].config.opacity = alpha;
    overlays_[index].dirty_alpha = true;
    vr::VROverlay()->SetOverlayAlpha(overlays_[index].handle, alpha);
}

void VROverlayManager::SetWristHudVisible(bool visible) {
    if (!available_ || wrist_handle_ == vr::k_ulOverlayHandleInvalid) {
        return;
    }
    wrist_visible_ = visible;
    if (visible) {
        vr::VROverlay()->ShowOverlay(wrist_handle_);
    } else {
        vr::VROverlay()->HideOverlay(wrist_handle_);
    }
}

void VROverlayManager::UpdateWristHudTexture(ID3D12Resource* texture) {
    if (!available_ || wrist_handle_ == vr::k_ulOverlayHandleInvalid || !texture) {
        return;
    }
    wrist_d3d12_tex_.m_pResource = texture;
    wrist_d3d12_tex_.m_pCommandQueue = device_.DirectQueue();
    wrist_d3d12_tex_.m_nNodeMask = 0;
    vr::Texture_t vr_tex{
        .handle = &wrist_d3d12_tex_,
        .eType = vr::TextureType_DirectX12,
        .eColorSpace = vr::ColorSpace_Auto};
    const auto tex_err = vr::VROverlay()->SetOverlayTexture(wrist_handle_, &vr_tex);
    if (tex_err != vr::VROverlayError_None) {
        LogOverlayError("SetWristHudTexture", tex_err);
    } else if (!wrist_texture_logged_) {
        log::Info("OpenVR: first wrist HUD texture submitted");
        wrist_texture_logged_ = true;
    }
    if (wrist_visible_) {
        vr::VROverlay()->ShowOverlay(wrist_handle_);
    }
}

void VROverlayManager::StartEventThread() {
    if (!available_ || running_.exchange(true)) {
        return;
    }
    event_thread_ = std::thread(&VROverlayManager::EventThreadProc, this);
}

void VROverlayManager::StopEventThread() {
    if (!running_.exchange(false)) {
        return;
    }
    if (event_thread_.joinable()) {
        event_thread_.join();
    }
}

void VROverlayManager::EventThreadProc() {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    while (running_.load(std::memory_order_relaxed)) {
        vr::VREvent_t event{};
        while (vr::VRSystem()->PollNextEvent(&event, sizeof(event))) {
            if (event.eventType == vr::VREvent_Quit) {
                running_ = false;
                break;
            }
        }
        Sleep(1);
    }
}

}  // namespace vro