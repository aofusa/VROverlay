#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace D3D12MA {
class Allocator;
}

namespace vro {

struct FrameContext {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint64_t present_time = 0;
};

class D3D12Device {
public:
    D3D12Device() = default;
    ~D3D12Device();

    bool Initialize();
    void Shutdown();

    [[nodiscard]] ID3D12Device* Device() const noexcept { return device_.Get(); }
    [[nodiscard]] ID3D12CommandQueue* DirectQueue() const noexcept { return direct_queue_.Get(); }
    [[nodiscard]] ID3D12CommandQueue* ComputeQueue() const noexcept { return compute_queue_.Get(); }
    [[nodiscard]] D3D12MA::Allocator* Allocator() const noexcept { return allocator_; }
    [[nodiscard]] DXGI_ADAPTER_DESC1 AdapterDesc() const noexcept { return adapter_desc_; }
    [[nodiscard]] IDXGIAdapter1* Adapter() const noexcept { return adapter_.Get(); }
    [[nodiscard]] LUID AdapterLuid() const noexcept { return adapter_desc_.AdapterLuid; }

    bool OpenSharedResourceFromDxgi(
        IDXGIResource* resource,
        Microsoft::WRL::ComPtr<ID3D12Resource>& out) const;

private:
    Microsoft::WRL::ComPtr<ID3D12Device> device_;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> direct_queue_;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> compute_queue_;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter_;
    DXGI_ADAPTER_DESC1 adapter_desc_{};
    D3D12MA::Allocator* allocator_ = nullptr;
};

}  // namespace vro