#include "OpenVRBridge/VROverlayManager.h"
#include "Config/OverlayAttach.h"
#include "OpenVRBridge/ControllerLookup.h"
#include "OpenVRBridge/HandAttachTransform.h"
#include "OpenVRBridge/TransformMath.h"
#include "UI/WristHudLayout.h"
#include "include/ConsoleLog.h"
#include "include/ThreadAffinity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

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

vr::HmdMatrix34_t ApplyLocalOffset(
    const vr::HmdMatrix34_t& base,
    float offset_x,
    float offset_y,
    float offset_z) {
    vr::HmdMatrix34_t transform = base;
    transform.m[0][3] += offset_x;
    transform.m[1][3] += offset_y;
    transform.m[2][3] += offset_z;
    return transform;
}

void LogOverlayError(const char* action, vr::EVROverlayError err) {
    if (err == vr::VROverlayError_None) {
        return;
    }
    const char* name = vr::VROverlay() ? vr::VROverlay()->GetOverlayErrorNameFromEnum(err) : "unknown";
    log::Warn("OpenVR %s failed: %s (%d)", action, name ? name : "unknown", static_cast<int>(err));
}

constexpr float kDesktopNearClipMeters = 0.001f;
constexpr float kDesktopNearClipMarginMeters = 0.005f;

}  // namespace

VROverlayManager::VROverlayManager(D3D12Device& device) : device_(device) {
    wrist_transform_ = HandAttachBaseTransform(HandAttachMode::LeftPalm);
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

vr::HmdMatrix34_t VROverlayManager::MakeWorldFixedTransform(
    const OverlayRuntimeState& state) const {
    if (state.has_world_rotation || state.grab_active) {
        return state.world_transform;
    }
    return TranslationTransform(state.world_x, state.world_y, state.world_z);
}

vr::VROverlayHandle_t VROverlayManager::OverlayHandle(size_t index) const noexcept {
    if (index >= overlays_.size()) {
        return vr::k_ulOverlayHandleInvalid;
    }
    return overlays_[index].handle;
}

bool VROverlayManager::TryGetOverlayWorldTransform(
    size_t index,
    vr::HmdMatrix34_t& out) const noexcept {
    if (!available_ || index >= overlays_.size()) {
        return false;
    }
    auto* overlay = vr::VROverlay();
    if (!overlay) {
        return false;
    }

    const auto handle = overlays_[index].handle;
    if (handle == vr::k_ulOverlayHandleInvalid) {
        return false;
    }

    vr::VROverlayTransformType transform_type = vr::VROverlayTransform_Invalid;
    if (overlay->GetOverlayTransformType(handle, &transform_type) != vr::VROverlayError_None) {
        return false;
    }

    if (transform_type == vr::VROverlayTransform_Absolute) {
        vr::ETrackingUniverseOrigin origin = vr::TrackingUniverseStanding;
        return overlay->GetOverlayTransformAbsolute(handle, &origin, &out) == vr::VROverlayError_None;
    }

    if (transform_type == vr::VROverlayTransform_TrackedDeviceRelative) {
        vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid;
        vr::HmdMatrix34_t device_to_overlay{};
        if (overlay->GetOverlayTransformTrackedDeviceRelative(
                handle, &device, &device_to_overlay) != vr::VROverlayError_None ||
            device == vr::k_unTrackedDeviceIndexInvalid) {
            return false;
        }

        std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
        vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
            vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
        if (!poses[device].bPoseIsValid) {
            return false;
        }
        out = Multiply34(poses[device].mDeviceToAbsoluteTracking, device_to_overlay);
        return true;
    }

    return false;
}

bool VROverlayManager::TryGetWristHudWorldTransform(vr::HmdMatrix34_t& out) const noexcept {
    if (!available_ || wrist_handle_ == vr::k_ulOverlayHandleInvalid) {
        return false;
    }
    auto* overlay = vr::VROverlay();
    if (!overlay) {
        return false;
    }

    vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid;
    vr::HmdMatrix34_t device_to_overlay{};
    if (overlay->GetOverlayTransformTrackedDeviceRelative(
            wrist_handle_, &device, &device_to_overlay) != vr::VROverlayError_None ||
        device == vr::k_unTrackedDeviceIndexInvalid) {
        return false;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
    if (!poses[device].bPoseIsValid) {
        return false;
    }

    out = Multiply34(poses[device].mDeviceToAbsoluteTracking, device_to_overlay);
    return true;
}

void VROverlayManager::ApplyGrabTransform(size_t index, const OverlayRuntimeState& state) {
    if (!available_ || index >= overlays_.size() || !state.grab_active) {
        return;
    }
    auto& ov = overlays_[index];
    auto* overlay = vr::VROverlay();
    if (!overlay || ov.handle == vr::k_ulOverlayHandleInvalid || !state.visible) {
        return;
    }

    auto transform = MakeWorldFixedTransform(state);
    vr::TrackedDevicePose_t hmd_pose{};
    if (GetHmdPose(hmd_pose)) {
        transform = ClearNearClipFromHmd(transform, hmd_pose);
    }
    overlay->SetOverlayTransformAbsolute(ov.handle, vr::TrackingUniverseStanding, &transform);
    overlay->SetOverlayWidthInMeters(ov.handle, state.width_meters);
    overlay->SetOverlayAlpha(ov.handle, state.opacity);
    overlay->ShowOverlay(ov.handle);
}

vr::HmdMatrix34_t VROverlayManager::HandAttachTransform(
    HandAttachMode mode,
    const OverlayRuntimeState& state) const {
    if (state.has_custom_attach_transform) {
        return state.attach_transform;
    }
    const auto base = HandAttachBaseTransform(mode);
    return ApplyLocalOffset(
        base,
        state.attach_offset_x,
        state.attach_offset_y,
        state.attach_offset_z);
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
        overlay->SetOverlayFlag(
            ov.handle, vr::VROverlayFlags_IgnoreTextureAlpha, true);
        overlay->SetOverlayFlag(
            ov.handle, vr::VROverlayFlags_SortWithNonSceneOverlays, true);
        overlay->SetOverlaySortOrder(ov.handle, 100u);
        if (HandAttachIsWorldFixed(cfg.hand_attach)) {
            OverlayRuntimeState state{};
            state.world_x = cfg.has_custom_placement ? cfg.place_x : cfg.pos_x;
            state.world_y = cfg.has_custom_placement ? cfg.place_y : cfg.pos_y;
            state.world_z = cfg.has_custom_placement ? cfg.place_z : cfg.pos_z;
            const auto transform = MakeWorldFixedTransform(state);
            overlay->SetOverlayTransformAbsolute(
                ov.handle, vr::TrackingUniverseStanding, &transform);
            log::Info(
                "OpenVR: overlay '%s' attached to world-fixed space",
                WideToUtf8(cfg.name).c_str());
        } else if (HandAttachUsesRightController(cfg.hand_attach) ||
                   HandAttachUsesLeftController(cfg.hand_attach)) {
            const uint32_t controller = HandAttachUsesLeftController(cfg.hand_attach)
                ? FindLeftController()
                : FindRightController();
            if (controller != vr::k_unTrackedDeviceIndexInvalid) {
                if (HandAttachUsesLeftController(cfg.hand_attach)) {
                    left_controller_ = controller;
                } else {
                    right_controller_ = controller;
                }
                OverlayRuntimeState state{
                    .attach = cfg.hand_attach,
                    .attach_offset_x = cfg.pos_x,
                    .attach_offset_y = cfg.pos_y,
                    .attach_offset_z = cfg.pos_z,
                    .has_custom_attach_transform = cfg.has_custom_attach_transform};
                if (cfg.has_custom_attach_transform) {
                    for (int row = 0; row < 3; ++row) {
                        for (int col = 0; col < 4; ++col) {
                            state.attach_transform.m[row][col] = cfg.attach_transform[row][col];
                        }
                    }
                }
                const auto transform = HandAttachTransform(cfg.hand_attach, state);
                overlay->SetOverlayTransformTrackedDeviceRelative(
                    ov.handle, controller, &transform);
                log::Info(
                    "OpenVR: overlay '%s' attached to controller index %u (%s)",
                    WideToUtf8(cfg.name).c_str(),
                    controller,
                    WideToUtf8(HandAttachToString(cfg.hand_attach)).c_str());
            } else {
                OverlayRuntimeState state{.opacity = cfg.opacity};
                ApplyHeadAnchoredFallback(overlay, ov, state);
                log::WarnW(
                    L"OpenVR: overlay '%s' using head fallback until controller is ready",
                    cfg.name.c_str());
            }
        } else if (cfg.has_custom_attach_transform) {
            vr::HmdMatrix34_t attach_transform{};
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 4; ++col) {
                    attach_transform.m[row][col] = cfg.attach_transform[row][col];
                }
            }
            overlay->SetOverlayTransformTrackedDeviceRelative(
                ov.handle, vr::k_unTrackedDeviceIndex_Hmd, &attach_transform);
        } else {
            const auto transform = MakeHeadAnchoredTransform(cfg);
            overlay->SetOverlayTransformAbsolute(ov.handle, vr::TrackingUniverseStanding, &transform);
        }
        if (cfg.visible) {
            overlay->ShowOverlay(ov.handle);
        } else {
            overlay->HideOverlay(ov.handle);
        }
        overlays_.push_back(ov);
    }
    SubmitPlaceholderTextures();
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
    const float width = WristHudWidthMeters(config.width_meters, config.display_mode);
    overlay->SetOverlayWidthInMeters(wrist_handle_, width);
    overlay->SetOverlayAlpha(wrist_handle_, 1.0f);
    overlay->SetOverlayFlag(
        wrist_handle_, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);
    overlay->SetOverlayFlag(
        wrist_handle_, vr::VROverlayFlags_SortWithNonSceneOverlays, true);
    wrist_visible_ = true;
    overlay->ShowOverlay(wrist_handle_);
    log::Info("Wrist HUD overlay created");
    return true;
}

uint32_t VROverlayManager::ControllerForAttach(HandAttachMode mode) const {
    if (HandAttachUsesLeftController(mode)) {
        return left_controller_;
    }
    if (HandAttachUsesRightController(mode)) {
        return right_controller_;
    }
    return vr::k_unTrackedDeviceIndexInvalid;
}

bool VROverlayManager::EnsurePlaceholderTexture() {
    if (placeholder_ready_ && placeholder_texture_) {
        return true;
    }

    auto* d3d = device_.Device();
    if (!d3d) {
        return false;
    }

    constexpr uint32_t kWidth = 64;
    constexpr uint32_t kHeight = 36;
    std::vector<uint32_t> pixels(static_cast<size_t>(kWidth) * kHeight, 0xFF2A4A8A);

    D3D12_RESOURCE_DESC tex_desc{};
    tex_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex_desc.Width = kWidth;
    tex_desc.Height = kHeight;
    tex_desc.DepthOrArraySize = 1;
    tex_desc.MipLevels = 1;
    tex_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    D3D12_HEAP_PROPERTIES default_heap{};
    default_heap.Type = D3D12_HEAP_TYPE_DEFAULT;

    if (FAILED(d3d->CreateCommittedResource(
            &default_heap,
            D3D12_HEAP_FLAG_NONE,
            &tex_desc,
            D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,
            IID_PPV_ARGS(&placeholder_texture_)))) {
        return false;
    }

    UINT64 upload_size = 0;
    UINT num_rows = 0;
    UINT64 row_size = 0;
    d3d->GetCopyableFootprints(
        &tex_desc, 0, 1, 0, nullptr, &num_rows, &row_size, &upload_size);

    D3D12_HEAP_PROPERTIES upload_heap{};
    upload_heap.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC upload_desc{};
    upload_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upload_desc.Width = upload_size;
    upload_desc.Height = 1;
    upload_desc.DepthOrArraySize = 1;
    upload_desc.MipLevels = 1;
    upload_desc.Format = DXGI_FORMAT_UNKNOWN;
    upload_desc.SampleDesc.Count = 1;
    upload_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer;
    if (FAILED(d3d->CreateCommittedResource(
            &upload_heap,
            D3D12_HEAP_FLAG_NONE,
            &upload_desc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&upload_buffer)))) {
        placeholder_texture_.Reset();
        return false;
    }

    void* mapped = nullptr;
    if (FAILED(upload_buffer->Map(0, nullptr, &mapped)) || !mapped) {
        placeholder_texture_.Reset();
        return false;
    }

    auto* dst_bytes = static_cast<uint8_t*>(mapped);
    for (UINT row = 0; row < num_rows; ++row) {
        std::memcpy(
            dst_bytes + static_cast<size_t>(row) * row_size,
            pixels.data() + static_cast<size_t>(row) * kWidth,
            static_cast<size_t>(kWidth) * sizeof(uint32_t));
    }
    upload_buffer->Unmap(0, nullptr);

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> alloc;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    if (FAILED(d3d->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) ||
        FAILED(d3d->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            alloc.Get(),
            nullptr,
            IID_PPV_ARGS(&list))) ||
        FAILED(d3d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        placeholder_texture_.Reset();
        return false;
    }

    D3D12_TEXTURE_COPY_LOCATION dst_loc{
        .pResource = placeholder_texture_.Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    footprint.Footprint.Width = kWidth;
    footprint.Footprint.Height = kHeight;
    footprint.Footprint.Depth = 1;
    footprint.Footprint.RowPitch = static_cast<UINT>(row_size);
    footprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    D3D12_TEXTURE_COPY_LOCATION src_loc{
        .pResource = upload_buffer.Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,
        .PlacedFootprint = footprint};
    list->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = placeholder_texture_.Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    list->ResourceBarrier(1, &barrier);
    list->Close();

    ID3D12CommandList* lists[] = {list.Get()};
    device_.DirectQueue()->ExecuteCommandLists(1, lists);
    const uint64_t fence_value = 1;
    device_.DirectQueue()->Signal(fence.Get(), fence_value);
    if (fence->GetCompletedValue() < fence_value) {
        HANDLE event = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        if (event) {
            fence->SetEventOnCompletion(fence_value, event);
            WaitForSingleObject(event, INFINITE);
            CloseHandle(event);
        }
    }

    placeholder_ready_ = true;
    log::Info("OpenVR: placeholder desktop texture ready");
    return true;
}

void VROverlayManager::SubmitPlaceholderTextures() {
    if (!EnsurePlaceholderTexture()) {
        return;
    }
    for (size_t i = 0; i < overlays_.size(); ++i) {
        if (!overlays_[i].config.visible) {
            continue;
        }
        SetOverlayTexture(i, placeholder_texture_.Get(), overlays_[i].config.opacity);
    }
}

void VROverlayManager::ApplyHeadAnchoredFallback(
    vr::IVROverlay* overlay,
    DesktopOverlay& ov,
    const OverlayRuntimeState& state) const {
    OverlayConfig cfg = ov.config;
    cfg.pos_x = 0.0f;
    cfg.pos_y = 0.0f;
    cfg.pos_z = -1.5f;
    auto transform = MakeHeadAnchoredTransform(cfg);
    vr::TrackedDevicePose_t hmd_pose{};
    if (GetHmdPose(hmd_pose)) {
        transform = ClearNearClipFromHmd(transform, hmd_pose);
    }
    constexpr float kFallbackWidth = 1.5f;
    overlay->SetOverlayTransformAbsolute(
        ov.handle, vr::TrackingUniverseStanding, &transform);
    overlay->SetOverlayWidthInMeters(ov.handle, kFallbackWidth);
    overlay->SetOverlayAlpha(ov.handle, state.opacity);
    overlay->ShowOverlay(ov.handle);
}

void VROverlayManager::ApplyOverlayTransform(
    size_t index,
    const OverlayRuntimeState& state,
    uint32_t left,
    uint32_t right) {
    if (!available_ || index >= overlays_.size()) {
        return;
    }
    auto& ov = overlays_[index];
    ov.config.visible = state.visible;
    ov.config.opacity = state.opacity;
    ov.config.hand_attach = state.attach;
    ov.config.width_meters = state.width_meters;

    auto* overlay = vr::VROverlay();
    if (!state.visible) {
        overlay->HideOverlay(ov.handle);
        return;
    }

    vr::TrackedDevicePose_t hmd_pose{};
    const bool have_hmd_pose = GetHmdPose(hmd_pose);

    if (state.grab_active) {
        auto transform = MakeWorldFixedTransform(state);
        if (have_hmd_pose) {
            transform = ClearNearClipFromHmd(transform, hmd_pose);
        }
        overlay->SetOverlayTransformAbsolute(
            ov.handle, vr::TrackingUniverseStanding, &transform);
        overlay->SetOverlayWidthInMeters(ov.handle, ov.config.width_meters);
        overlay->SetOverlayAlpha(ov.handle, state.opacity);
        overlay->ShowOverlay(ov.handle);
        return;
    }

    if (HandAttachIsWorldFixed(state.attach)) {
        auto transform = MakeWorldFixedTransform(state);
        if (have_hmd_pose) {
            transform = ClearNearClipFromHmd(transform, hmd_pose);
        }
        overlay->SetOverlayTransformAbsolute(
            ov.handle, vr::TrackingUniverseStanding, &transform);
        overlay->SetOverlayWidthInMeters(ov.handle, ov.config.width_meters);
    } else if (HandAttachUsesLeftController(state.attach) ||
               HandAttachUsesRightController(state.attach)) {
        uint32_t controller =
            HandAttachUsesLeftController(state.attach) ? left : right;
        if (controller == vr::k_unTrackedDeviceIndexInvalid) {
            const uint32_t cached = HandAttachUsesLeftController(state.attach)
                ? left_controller_
                : right_controller_;
            if (cached != vr::k_unTrackedDeviceIndexInvalid &&
                vrctrl::IsConnectedController(cached)) {
                controller = cached;
            }
        }
        if (controller == vr::k_unTrackedDeviceIndexInvalid) {
            ApplyHeadAnchoredFallback(overlay, ov, state);
            return;
        }
        auto transform = HandAttachTransform(state.attach, state);
        if (have_hmd_pose) {
            transform = AdjustTrackedTransformForNearClip(controller, transform, hmd_pose);
        }
        const auto attach_err = overlay->SetOverlayTransformTrackedDeviceRelative(
            ov.handle, controller, &transform);
        LogOverlayError("SetOverlayTransformTrackedDeviceRelative", attach_err);
        overlay->SetOverlayWidthInMeters(ov.handle, ov.config.width_meters);
    } else {
        if (state.has_custom_attach_transform) {
            auto transform = state.attach_transform;
            if (have_hmd_pose) {
                transform = AdjustTrackedTransformForNearClip(
                    vr::k_unTrackedDeviceIndex_Hmd, transform, hmd_pose);
            }
            const auto attach_err = overlay->SetOverlayTransformTrackedDeviceRelative(
                ov.handle, vr::k_unTrackedDeviceIndex_Hmd, &transform);
            LogOverlayError("SetOverlayTransformTrackedDeviceRelative", attach_err);
        } else {
            OverlayConfig cfg = ov.config;
            cfg.pos_x = state.attach_offset_x;
            cfg.pos_y = state.attach_offset_y;
            cfg.pos_z = state.attach_offset_z;
            auto transform = MakeHeadAnchoredTransform(cfg);
            if (have_hmd_pose) {
                transform = ClearNearClipFromHmd(transform, hmd_pose);
            }
            overlay->SetOverlayTransformAbsolute(
                ov.handle, vr::TrackingUniverseStanding, &transform);
        }
        overlay->SetOverlayWidthInMeters(ov.handle, ov.config.width_meters);
    }

    overlay->SetOverlayAlpha(ov.handle, state.opacity);
    overlay->ShowOverlay(ov.handle);
}

void VROverlayManager::UpdateTrackingTransforms(OverlayController& controller) {
    if (!available_) {
        return;
    }

    vr::TrackedDevicePose_t hmd_pose{};
    const bool have_hmd_pose = GetHmdPose(hmd_pose);
    if (have_hmd_pose) {
        for (size_t i = 0; i < controller.Count(); ++i) {
            auto& state = controller.MutableState(i);
            if (!HandAttachIsWorldFixed(state.attach) || !state.align_world_to_hmd_pending) {
                continue;
            }
            state.world_transform = MakeHmdFacingTransform(
                hmd_pose.mDeviceToAbsoluteTracking,
                1.5f);
            state.has_world_rotation = true;
            state.align_world_to_hmd_pending = false;
            OverlayController::SyncWorldTranslation(state);
        }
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

    uint32_t left = FindLeftController();
    if (left != vr::k_unTrackedDeviceIndexInvalid) {
        if (left != left_controller_) {
            log::Info("OpenVR: left controller tracked (index %u)", left);
            left_controller_ = left;
            left_controller_warned_ = false;
        }
    } else if (left_controller_ != vr::k_unTrackedDeviceIndexInvalid &&
               vrctrl::IsConnectedController(left_controller_)) {
        left = left_controller_;
    } else if (!left_controller_warned_) {
        log::Warn("OpenVR: left controller not found; wrist HUD transform not updated");
        left_controller_warned_ = true;
        left_controller_ = vr::k_unTrackedDeviceIndexInvalid;
    }

    for (size_t i = 0; i < overlays_.size(); ++i) {
        if (i < controller.Count()) {
            ApplyOverlayTransform(i, controller.State(i), left, right);
        }
    }

    if (wrist_handle_ == vr::k_ulOverlayHandleInvalid) {
        return;
    }
    if (left != vr::k_unTrackedDeviceIndexInvalid) {
        const auto err = overlay->SetOverlayTransformTrackedDeviceRelative(
            wrist_handle_, left, &wrist_transform_);
        LogOverlayError("SetOverlayTransformTrackedDeviceRelative", err);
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
            log::Info(
                "OpenVR: first texture submitted for '%s' (overlay %zu, attach=%s)",
                WideToUtf8(cfg.name).c_str(),
                index,
                WideToUtf8(HandAttachToString(cfg.hand_attach)).c_str());
            overlay_texture_logged_[index] = true;
        }
    }
    overlay->SetOverlayAlpha(overlays_[index].handle, opacity);
    if (overlays_[index].config.visible) {
        overlay->ShowOverlay(overlays_[index].handle);
    }
}

void VROverlayManager::SetOverlayVisible(size_t index, bool visible) {
    if (!available_ || index >= overlays_.size()) {
        return;
    }
    overlays_[index].config.visible = visible;
    if (visible) {
        vr::VROverlay()->ShowOverlay(overlays_[index].handle);
    } else {
        vr::VROverlay()->HideOverlay(overlays_[index].handle);
    }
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

void VROverlayManager::SetWristHudDisplayMode(
    WristHudDisplayMode mode,
    float base_width_meters) {
    if (!available_ || wrist_handle_ == vr::k_ulOverlayHandleInvalid) {
        return;
    }
    const float width = WristHudWidthMeters(base_width_meters, mode);
    vr::VROverlay()->SetOverlayWidthInMeters(wrist_handle_, width);
}

vr::HmdMatrix34_t VROverlayManager::ClearNearClipFromHmd(
    const vr::HmdMatrix34_t& world_transform,
    const vr::TrackedDevicePose_t& hmd_pose) const noexcept {
    if (!hmd_pose.bPoseIsValid) {
        return world_transform;
    }

    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    ExtractTranslation(world_transform, ox, oy, oz);

    const auto& hmd = hmd_pose.mDeviceToAbsoluteTracking;
    const float hx = hmd.m[0][3];
    const float hy = hmd.m[1][3];
    const float hz = hmd.m[2][3];

    const float dx = ox - hx;
    const float dy = oy - hy;
    const float dz = oz - hz;
    const float dist_sq = dx * dx + dy * dy + dz * dz;
    const float min_dist = kDesktopNearClipMeters + kDesktopNearClipMarginMeters;
    const float min_dist_sq = min_dist * min_dist;
    if (dist_sq >= min_dist_sq || dist_sq < 1e-8f) {
        return world_transform;
    }

    const float dist = std::sqrt(dist_sq);
    const float scale = min_dist / dist;
    auto adjusted = world_transform;
    SetTranslation(adjusted, hx + dx * scale, hy + dy * scale, hz + dz * scale);
    return adjusted;
}

vr::HmdMatrix34_t VROverlayManager::AdjustTrackedTransformForNearClip(
    uint32_t device_index,
    const vr::HmdMatrix34_t& device_to_overlay,
    const vr::TrackedDevicePose_t& hmd_pose) const noexcept {
    if (device_index == vr::k_unTrackedDeviceIndexInvalid) {
        return device_to_overlay;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(
        vr::TrackingUniverseStanding, 0.0f, poses.data(), vr::k_unMaxTrackedDeviceCount);
    if (!poses[device_index].bPoseIsValid) {
        return device_to_overlay;
    }

    const auto world = Multiply34(poses[device_index].mDeviceToAbsoluteTracking, device_to_overlay);
    const auto adjusted_world = ClearNearClipFromHmd(world, hmd_pose);
    return Multiply34(InvertRigidTransform(poses[device_index].mDeviceToAbsoluteTracking), adjusted_world);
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