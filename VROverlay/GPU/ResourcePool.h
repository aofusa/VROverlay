#pragma once

#include "GPU/D3D12Device.h"

#include <atomic>
#include <d3d12.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <vector>

namespace D3D12MA {
class Allocation;
}

namespace vro {

inline constexpr size_t FRAME_LATENCY = 4;

struct ProcessedFrame {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    Microsoft::WRL::ComPtr<ID3D12Resource> present;
    D3D12MA::Allocation* allocation = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t slot = 0;
};

class ResourcePool {
public:
    explicit ResourcePool(D3D12Device& device);

    bool Initialize(uint32_t width, uint32_t height);
    void Shutdown();

    [[nodiscard]] uint32_t Width() const noexcept { return width_; }
    [[nodiscard]] uint32_t Height() const noexcept { return height_; }

    ProcessedFrame AcquireOutputSlot();
    bool CopyScratchToPresent(
        ID3D12Resource* scratch,
        uint32_t src_width,
        uint32_t src_height,
        uint32_t slot);
    bool FinalizeSlotForPresent(uint32_t slot);
    bool UploadCpuBGRAToPresent(
        const uint8_t* src,
        uint32_t src_width,
        uint32_t src_height,
        uint32_t src_pitch,
        uint32_t slot,
        float opacity,
        const std::atomic<bool>* cancel = nullptr);
    void ReleaseSlot(uint32_t slot);
    bool WaitForSlotPresentReady(uint32_t slot, const std::atomic<bool>* cancel = nullptr);
    bool CompositePointerOverlay(
        uint32_t slot,
        float u,
        float v,
        const std::atomic<bool>* cancel = nullptr);

    [[nodiscard]] ID3D12Resource* GetOutputTexture(uint32_t slot) const noexcept;
    [[nodiscard]] ID3D12Resource* GetPresentTexture(uint32_t slot) const noexcept;

private:
    bool EnsureDirectCopyContext();
    bool EnsureUploadBuffer();
    bool EnsureReadbackBuffer();
    bool WaitForGpu(uint64_t value, const std::atomic<bool>* cancel);
    void ScaleCpuBGRAToUpload(
        const uint8_t* src,
        uint32_t src_width,
        uint32_t src_height,
        uint32_t src_pitch,
        uint8_t alpha,
        const std::atomic<bool>* cancel);

    D3D12Device& device_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_LATENCY> output_textures_{};
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_LATENCY> present_textures_{};
    std::array<D3D12MA::Allocation*, FRAME_LATENCY> output_allocs_{};
    std::array<bool, FRAME_LATENCY> slot_free_{};
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> direct_alloc_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> direct_list_;
    Microsoft::WRL::ComPtr<ID3D12Fence> direct_fence_;
    HANDLE direct_event_ = nullptr;
    uint64_t direct_fence_value_ = 0;
    std::array<uint64_t, FRAME_LATENCY> slot_present_fence_{};
    uint32_t next_slot_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer_;
    void* upload_mapped_ = nullptr;
    uint32_t upload_row_pitch_ = 0;
    uint64_t upload_size_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> readback_buffer_;
    uint32_t readback_row_pitch_ = 0;
    uint64_t readback_size_ = 0;
};

}  // namespace vro