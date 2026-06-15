#pragma once

#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"
#include "include/LockFreeRingBuffer.h"

#include <d3d11.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <thread>
#include <wrl/client.h>

namespace vro {

inline constexpr uint8_t kDxgiStagingBufferCount = 3;

struct CapturedFrame {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint64_t present_time = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t staging_buffer = 0;
};

class DXGICapture {
public:
    explicit DXGICapture(D3D12Device& device);
    ~DXGICapture();

    bool Start(uint32_t monitor_index);
    void Stop();

    bool UploadStagingToPresent(
        ResourcePool& pool,
        uint32_t slot,
        uint32_t src_width,
        uint32_t src_height,
        uint8_t staging_buffer,
        float opacity,
        const std::atomic<bool>* cancel);

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] LockFreeRingBuffer<CapturedFrame, 8>& FrameBuffer() noexcept { return frame_ring_; }

private:
    void CaptureThreadProc(uint32_t monitor_index);

    D3D12Device& device_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    LockFreeRingBuffer<CapturedFrame, 8> frame_ring_;
    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> work_tex_;
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>, kDxgiStagingBufferCount> staging_tex_{};
    uint8_t staging_write_idx_ = 0;
};

}  // namespace vro