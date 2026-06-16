#pragma once

#include "GPU/D3D12Device.h"

#include <d3d11.h>
#include <atomic>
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

    [[nodiscard]] bool CanAcceptCapture() const noexcept {
        return d3d12_consumed_.load(std::memory_order_acquire);
    }

    bool CopyFrom(ID3D11Texture2D* src, const std::atomic<bool>* cancel = nullptr);
    bool BeginD3D12Access(const std::atomic<bool>* cancel = nullptr);
    void EndD3D12Access();
    void DiscardPendingFrame(const std::atomic<bool>* cancel = nullptr);
    bool CopySharedToLocal(D3D12Device& device, const std::atomic<bool>* cancel = nullptr);

    [[nodiscard]] ID3D12Resource* D3D12Texture() const noexcept { return d3d12_.Get(); }
    [[nodiscard]] ID3D12Resource* LocalScratch() const noexcept { return scratch_.Get(); }
    [[nodiscard]] bool HasPendingD3D12Access() const noexcept { return d3d12_acquired_; }

private:
    bool CreateSharedResources(
        D3D12Device& device,
        ID3D11Device* d3d11,
        ID3D11DeviceContext* d3d11_ctx,
        uint32_t width,
        uint32_t height);
    bool EnsureDirectCopyContext(D3D12Device& device);
    bool WaitForD3D11Copy(const std::atomic<bool>* cancel);
    void MarkD3D12Consumed() noexcept;

    D3D12Device* device_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> d3d11_;
    Microsoft::WRL::ComPtr<ID3D11Query> copy_done_query_;
    Microsoft::WRL::ComPtr<ID3D12Resource> d3d12_;
    Microsoft::WRL::ComPtr<ID3D12Resource> scratch_;
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex> d3d11_mutex_;
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex> d3d12_mutex_;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> direct_alloc_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> direct_list_;
    Microsoft::WRL::ComPtr<ID3D12Fence> direct_fence_;
    HANDLE direct_event_ = nullptr;
    uint64_t direct_fence_value_ = 0;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool d3d12_acquired_ = false;
    std::atomic<bool> d3d12_consumed_{true};
};

}  // namespace vro