#pragma once

#include "CaptureEngine/DXGICapture.h"
#include "GPU/D3D11SharedBridge.h"
#include "GPU/D3D12Device.h"
#include "include/LockFreeRingBuffer.h"

#include <atomic>
#include <string>
#include <thread>
#include <wrl/client.h>

namespace vro {

class WGCCapture {
public:
    explicit WGCCapture(D3D12Device& device);
    ~WGCCapture();

    bool Start(const std::wstring& window_title);
    void Stop();
    bool BeginFrame(const std::atomic<bool>* cancel = nullptr);
    void FinishFrame();
    void DiscardPendingFrame(const std::atomic<bool>* cancel = nullptr);
    bool CopyToLocalScratch(D3D12Device& device, const std::atomic<bool>* cancel = nullptr);
    [[nodiscard]] ID3D12Resource* LocalScratch() const noexcept;

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] LockFreeRingBuffer<CapturedFrame, 8>& FrameBuffer() noexcept { return frame_ring_; }

private:
    void CaptureThreadProc(std::wstring window_title);
    static HWND FindWindowByTitle(const std::wstring& title);

    D3D12Device& device_;
    D3D11SharedBridge bridge_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    LockFreeRingBuffer<CapturedFrame, 8> frame_ring_;
};

}  // namespace vro