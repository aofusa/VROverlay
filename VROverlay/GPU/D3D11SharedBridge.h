#pragma once

#include "GPU/D3D12Device.h"

#include <d3d11.h>
#include <cstdint>
#include <wrl/client.h>

namespace vro {

class D3D11SharedBridge {
public:
    bool EnsureSize(
        D3D12Device& device,
        ID3D11Device* d3d11,
        ID3D11DeviceContext* d3d11_ctx,
        uint32_t width,
        uint32_t height);
    void Shutdown();

    bool CopyFrom(ID3D11Texture2D* src);
    bool BeginD3D12Access();
    void EndD3D12Access();

    [[nodiscard]] ID3D12Resource* D3D12Texture() const noexcept { return d3d12_.Get(); }
    [[nodiscard]] bool HasPendingD3D12Access() const noexcept { return d3d12_acquired_; }

private:
    bool CreateSharedResources(
        D3D12Device& device,
        ID3D11Device* d3d11,
        ID3D11DeviceContext* d3d11_ctx,
        uint32_t width,
        uint32_t height);

    D3D12Device* device_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> d3d11_;
    Microsoft::WRL::ComPtr<ID3D12Resource> d3d12_;
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex> mutex_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool d3d12_acquired_ = false;
};

}  // namespace vro