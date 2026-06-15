#pragma once

#include "CaptureEngine/DXGICapture.h"
#include "CaptureEngine/WGCCapture.h"
#include "Config/ConfigManager.h"
#include "GPU/D3D12Device.h"
#include "GPU/ResourcePool.h"
#include "GPU/TransparencyProcessor.h"

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace vro {

struct RenderedOverlayFrame {
    size_t overlay_index = 0;
    ProcessedFrame processed;
    float opacity = 1.0f;
};

class CaptureRouter {
public:
    CaptureRouter(
        D3D12Device& device,
        ResourcePool& pool,
        TransparencyProcessor& transparency);

    bool Configure(const std::vector<OverlayConfig>& configs);
    void Start();
    void Stop();

    [[nodiscard]] bool PopRenderedFrame(RenderedOverlayFrame& out);
    void SetOpacity(size_t index, float opacity);

private:
    struct OverlayInstance {
        OverlayConfig config;
        std::unique_ptr<DXGICapture> dxgi;
        std::unique_ptr<WGCCapture> wgc;
        float opacity = 1.0f;
    };

    void RenderThreadProc();

    D3D12Device& device_;
    ResourcePool& pool_;
    TransparencyProcessor& transparency_;
    std::vector<OverlayInstance> overlays_;
    std::atomic<bool> running_{false};
    std::thread render_thread_;
    LockFreeRingBuffer<RenderedOverlayFrame, 16> rendered_ring_;
};

}  // namespace vro