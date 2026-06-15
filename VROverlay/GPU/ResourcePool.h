#pragma once

#include "GPU/D3D12Device.h"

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
    void ReleaseSlot(uint32_t slot);

    [[nodiscard]] ID3D12Resource* GetOutputTexture(uint32_t slot) const noexcept;
    [[nodiscard]] ID3D12Resource* GetPresentTexture(uint32_t slot) const noexcept;

private:
    bool EnsureDirectCopyContext();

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
    uint32_t next_slot_ = 0;
};

}  // namespace vro