#pragma once

#include "Config/ConfigManager.h"
#include "GPU/D3D12Device.h"
#include "OpenVRBridge/OverlayController.h"

#include <atomic>
#include <openvr.h>
#include <string>
#include <thread>
#include <vector>
#include <wrl/client.h>

namespace vro {

struct DesktopOverlay {
    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    OverlayConfig config;
    bool dirty_alpha = false;
};

class VROverlayManager {
public:
    explicit VROverlayManager(D3D12Device& device);
    ~VROverlayManager();

    bool Initialize();
    void Shutdown();

    bool CreateOverlays(const std::vector<OverlayConfig>& configs);
    bool CreateWristHud(const WristHudConfig& config);

    void SetOverlayTexture(size_t index, ID3D12Resource* texture, float opacity);
    void SetOverlayOpacity(size_t index, float alpha);
    void SetOverlayVisible(size_t index, bool visible);
    void UpdateWristHudTexture(ID3D12Resource* texture);
    void SetWristHudVisible(bool visible);
    void SetWristHudDisplayMode(WristHudDisplayMode mode, float base_width_meters);
    void UpdateTrackingTransforms(OverlayController& controller);
    void ApplyGrabTransform(size_t index, const OverlayRuntimeState& state);

    [[nodiscard]] bool TryGetOverlayWorldTransform(
        size_t index,
        vr::HmdMatrix34_t& out) const noexcept;

    void StartEventThread();
    void StopEventThread();

    [[nodiscard]] bool IsAvailable() const noexcept { return available_.load(); }
    [[nodiscard]] vr::IVROverlay* Overlay() const noexcept { return vr::VROverlay(); }
    [[nodiscard]] vr::VROverlayHandle_t WristHudHandle() const noexcept { return wrist_handle_; }
    [[nodiscard]] vr::VROverlayHandle_t OverlayHandle(size_t index) const noexcept;
    [[nodiscard]] uint32_t LeftControllerIndex() const noexcept { return left_controller_; }
    [[nodiscard]] uint32_t RightControllerIndex() const noexcept { return right_controller_; }
    [[nodiscard]] vr::HmdMatrix34_t WristTransform() const noexcept { return wrist_transform_; }
    [[nodiscard]] bool TryGetWristHudWorldTransform(vr::HmdMatrix34_t& out) const noexcept;

private:
    void EventThreadProc();
    vr::HmdMatrix34_t MakeHeadAnchoredTransform(const OverlayConfig& cfg) const;
    vr::HmdMatrix34_t MakeWorldFixedTransform(const OverlayRuntimeState& state) const;
    vr::HmdMatrix34_t HandAttachTransform(HandAttachMode mode, const OverlayRuntimeState& state) const;
    uint32_t FindLeftController() const;
    uint32_t FindRightController() const;
    uint32_t ControllerForAttach(HandAttachMode mode) const;
    bool GetHmdPose(vr::TrackedDevicePose_t& out) const;
    void ApplyOverlayTransform(
        size_t index,
        const OverlayRuntimeState& state,
        uint32_t left,
        uint32_t right);
    void ApplyHeadAnchoredFallback(
        vr::IVROverlay* overlay,
        DesktopOverlay& ov,
        const OverlayRuntimeState& state) const;
    bool EnsurePlaceholderTexture();
    void SubmitPlaceholderTextures();
    vr::HmdMatrix34_t ClearNearClipFromHmd(
        const vr::HmdMatrix34_t& world_transform,
        const vr::TrackedDevicePose_t& hmd_pose) const noexcept;
    vr::HmdMatrix34_t AdjustTrackedTransformForNearClip(
        uint32_t device_index,
        const vr::HmdMatrix34_t& device_to_overlay,
        const vr::TrackedDevicePose_t& hmd_pose) const noexcept;

    D3D12Device& device_;
    std::vector<DesktopOverlay> overlays_;
    vr::VROverlayHandle_t wrist_handle_ = vr::k_ulOverlayHandleInvalid;
    vr::HmdMatrix34_t wrist_transform_{};
    bool wrist_visible_ = false;
    uint32_t left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    uint32_t right_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    bool left_controller_warned_ = false;
    bool right_controller_warned_ = false;
    std::vector<bool> overlay_texture_logged_;
    std::vector<vr::D3D12TextureData_t> overlay_d3d12_tex_;
    vr::D3D12TextureData_t wrist_d3d12_tex_{};
    bool wrist_texture_logged_ = false;
    Microsoft::WRL::ComPtr<ID3D12Resource> placeholder_texture_;
    bool placeholder_ready_ = false;
    std::atomic<bool> available_{false};
    std::atomic<bool> running_{false};
    std::thread event_thread_;
};

}  // namespace vro