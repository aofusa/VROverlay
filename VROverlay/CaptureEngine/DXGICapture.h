#pragma once

#include "GPU/D3D11SharedBridge.h"
#include "GPU/D3D12Device.h"
#include "include/LockFreeRingBuffer.h"

#include <d3d11.h>
#include <atomic>
#include <cstdint>
#include <thread>
#include <wrl/client.h>

namespace vro {

struct CapturedFrame {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint64_t present_time = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

class DXGICapture {
public:
    explicit DXGICapture(D3D12Device& device);
    ~DXGICapture();

    bool Start(uint32_t monitor_index);
    void Stop();
    bool BeginFrame();
    void FinishFrame();
    void DiscardPendingFrame();
    bool CopyToLocalScratch(D3D12Device& device);
    [[nodiscard]] ID3D12Resource* LocalScratch() const noexcept;

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] LockFreeRingBuffer<CapturedFrame, 8>& FrameBuffer() noexcept { return frame_ring_; }

private:
    void CaptureThreadProc(uint32_t monitor_index);

    D3D12Device& device_;
    D3D11SharedBridge bridge_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    LockFreeRingBuffer<CapturedFrame, 8> frame_ring_;
    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx_;
};

}  // namespace vro