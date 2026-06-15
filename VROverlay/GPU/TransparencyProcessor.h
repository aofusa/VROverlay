#pragma once

#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"

#include <d3d12.h>
#include <filesystem>
#include <wrl/client.h>

namespace vro {

class TransparencyProcessor {
public:
    explicit TransparencyProcessor(D3D12Device& device);

    bool Initialize(const std::filesystem::path& shader_dir);
    void Shutdown();

    bool Process(
        ID3D12Resource* src,
        ID3D12Resource* dst,
        float alpha,
        uint32_t width,
        uint32_t height);

    [[nodiscard]] ID3D12CommandQueue* Queue() const noexcept { return device_.ComputeQueue(); }

private:
    bool CreateRootSignature();
    bool CreatePipeline(const std::filesystem::path& shader_dir);
    void Transition(
        ID3D12GraphicsCommandList* cmd,
        ID3D12Resource* res,
        D3D12_RESOURCE_STATES before,
        D3D12_RESOURCE_STATES after);

    D3D12Device& device_;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_sig_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso_;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> cmd_alloc_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> cmd_list_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srv_uav_heap_;
    uint32_t descriptor_size_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
    HANDLE fence_event_ = nullptr;
    uint64_t fence_value_ = 0;
};

}  // namespace vro