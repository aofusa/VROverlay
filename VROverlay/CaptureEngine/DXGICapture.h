#pragma once

#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"
#include "include/LockFreeRingBuffer.h"

#include <d3d11.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>
#include <wrl/client.h>

namespace vro {

inline constexpr uint8_t kDxgiStagingBufferCount = 3;

struct CapturedFrame {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint64_t present_time = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t scaled_buffer = 0;
};

class DXGICapture {
public:
    explicit DXGICapture(D3D12Device& device);
    ~DXGICapture();

    void SetPresentTarget(uint32_t width, uint32_t height) noexcept;

    bool Start(uint32_t monitor_index);
    void Stop();

    bool UploadScaledToPresent(
        ResourcePool& pool,
        uint32_t slot,
        uint8_t scaled_buffer,
        size_t overlay_index,
        float opacity,
        const std::atomic<bool>* cancel);

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] LockFreeRingBuffer<CapturedFrame, 8>& FrameBuffer() noexcept { return frame_ring_; }

private:
    void CaptureThreadProc(uint32_t monitor_index);
    void EnsureScaledBuffers();

    D3D12Device& device_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    LockFreeRingBuffer<CapturedFrame, 8> frame_ring_;
    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> work_tex_;
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>, kDxgiStagingBufferCount> staging_tex_{};
    std::array<std::vector<uint8_t>, kDxgiStagingBufferCount> scaled_buffers_{};
    uint8_t staging_write_idx_ = 0;
    uint32_t capture_width_ = 0;
    uint32_t capture_height_ = 0;
    uint32_t present_width_ = 0;
    uint32_t present_height_ = 0;
    uint32_t scaled_pitch_ = 0;
};

}  // namespace vro