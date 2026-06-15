#pragma once

#include "Config/ConfigManager.h"
#include "GPU/D3D12Device.h"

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
    void UpdateWristHudTexture(ID3D12Resource* texture);
    void SetWristHudVisible(bool visible);
    void UpdateTrackingTransforms();

    void StartEventThread();
    void StopEventThread();

    [[nodiscard]] bool IsAvailable() const noexcept { return available_.load(); }
    [[nodiscard]] vr::IVROverlay* Overlay() const noexcept { return vr::VROverlay(); }

private:
    void EventThreadProc();
    vr::HmdMatrix34_t MakeHeadAnchoredTransform(const OverlayConfig& cfg) const;
    vr::HmdMatrix34_t MakeLeftWristTransform() const;
    vr::HmdMatrix34_t MakeRightHandDorsalTransform() const;
    vr::HmdMatrix34_t MakeRightHandPalmTransform() const;
    vr::HmdMatrix34_t HandAttachTransform(HandAttachMode mode) const;
    uint32_t FindLeftController() const;
    uint32_t FindRightController() const;
    bool GetHmdPose(vr::TrackedDevicePose_t& out) const;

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
    std::atomic<bool> available_{false};
    std::atomic<bool> running_{false};
    std::thread event_thread_;
};

}  // namespace vro