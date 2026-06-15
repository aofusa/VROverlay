#include "CaptureEngine/CaptureRouter.h"
#include "include/ConsoleLog.h"
#include "include/ThreadAffinity.h"

#include <algorithm>

namespace vro {
namespace {

struct BridgeAccessGuard {
    WGCCapture* wgc = nullptr;
    bool active = false;

    ~BridgeAccessGuard() {
        Release();
    }

    void Release() {
        if (!active) {
            return;
        }
        active = false;
        if (wgc) {
            wgc->FinishFrame();
        }
    }
};

template<typename PopFn>
bool PopLatestFrame(PopFn pop, CapturedFrame& out) {
    CapturedFrame latest{};
    bool got = false;
    CapturedFrame tmp{};
    while (pop(tmp)) {
        latest = std::move(tmp);
        got = true;
    }
    if (got) {
        out = std::move(latest);
    }
    return got;
}

}  // namespace

CaptureRouter::CaptureRouter(
    D3D12Device& device,
    ResourcePool& pool,
    TransparencyProcessor& transparency)
    : device_(device), pool_(pool), transparency_(transparency) {}

bool CaptureRouter::Configure(const std::vector<OverlayConfig>& configs) {
    Stop();
    overlays_.clear();
    overlays_.reserve(configs.size());

    for (const auto& cfg : configs) {
        OverlayInstance inst{.config = cfg, .opacity = cfg.opacity};
        if (cfg.capture_mode == CaptureMode::WGC) {
            inst.wgc = std::make_unique<WGCCapture>(device_);
        } else {
            inst.dxgi = std::make_unique<DXGICapture>(device_);
        }
        overlays_.push_back(std::move(inst));
    }
    return true;
}

void CaptureRouter::Start() {
    if (running_.exchange(true)) {
        return;
    }

    for (size_t i = 0; i < overlays_.size(); ++i) {
        auto& o = overlays_[i];
        if (o.wgc) {
            o.wgc->Start(o.config.window_title);
        } else if (o.dxgi) {
            o.dxgi->Start(o.config.monitor_index);
        }
    }

    render_thread_ = std::thread(&CaptureRouter::RenderThreadProc, this);
}

void CaptureRouter::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    for (auto& o : overlays_) {
        if (o.dxgi) {
            o.dxgi->Stop();
        }
        if (o.wgc) {
            o.wgc->Stop();
        }
    }
    if (render_thread_.joinable()) {
        render_thread_.join();
    }
    rendered_ring_.clear();
}

void CaptureRouter::SetOpacity(size_t index, float opacity) {
    if (index < overlays_.size()) {
        overlays_[index].opacity = std::clamp(opacity, 0.0f, 1.0f);
        overlays_[index].config.opacity = overlays_[index].opacity;
    }
}

bool CaptureRouter::PopRenderedFrame(RenderedOverlayFrame& out) {
    return rendered_ring_.pop(out);
}

void CaptureRouter::RenderThreadProc() {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    while (running_.load(std::memory_order_relaxed)) {
        bool any = false;
        for (size_t i = 0; i < overlays_.size(); ++i) {
            auto& o = overlays_[i];
            CapturedFrame captured{};
            bool got = false;
            if (o.dxgi) {
                got = PopLatestFrame(
                    [&o](CapturedFrame& frame) { return o.dxgi->FrameBuffer().pop(frame); },
                    captured);
            } else if (o.wgc) {
                got = PopLatestFrame(
                    [&o](CapturedFrame& frame) { return o.wgc->FrameBuffer().pop(frame); },
                    captured);
            }
            if (!got) {
                continue;
            }
            if (o.wgc && !captured.texture) {
                continue;
            }

            static bool first_capture_logged = false;
            if (!first_capture_logged) {
                log::Info(
                    "Capture router: first captured frame (%ux%u)",
                    captured.width,
                    captured.height);
                first_capture_logged = true;
            }

            auto slot = pool_.AcquireOutputSlot();
            if (!slot.present) {
                static bool logged = false;
                if (!logged) {
                    log::Warn("Capture router: no free present slot");
                    logged = true;
                }
                continue;
            }

            bool uploaded = false;
            if (o.dxgi) {
                uploaded = o.dxgi->UploadStagingToPresent(
                    pool_,
                    slot.slot,
                    captured.width,
                    captured.height,
                    captured.staging_buffer,
                    o.opacity,
                    &running_);
            } else if (o.wgc) {
                BridgeAccessGuard bridge{};
                if (!o.wgc->BeginFrame()) {
                    o.wgc->DiscardPendingFrame();
                    pool_.ReleaseSlot(slot.slot);
                    continue;
                }
                bridge.wgc = o.wgc.get();
                bridge.active = true;

                if (!transparency_.Process(
                        captured.texture.Get(),
                        slot.texture.Get(),
                        o.opacity,
                        captured.width,
                        captured.height)) {
                    pool_.ReleaseSlot(slot.slot);
                    continue;
                }
                bridge.Release();
                uploaded = pool_.FinalizeSlotForPresent(slot.slot);
            }

            if (!uploaded) {
                pool_.ReleaseSlot(slot.slot);
                if (!running_.load(std::memory_order_relaxed)) {
                    break;
                }
                continue;
            }

            static bool first_present_logged = false;
            if (!first_present_logged) {
                log::Info("Capture router: first desktop frame ready for OpenVR");
                first_present_logged = true;
            }

            RenderedOverlayFrame rf{
                .overlay_index = i,
                .processed = slot,
                .opacity = o.opacity};
            if (!rendered_ring_.push(std::move(rf))) {
                RenderedOverlayFrame discard{};
                static_cast<void>(rendered_ring_.pop(discard));
                if (discard.processed.slot < FRAME_LATENCY) {
                    pool_.ReleaseSlot(discard.processed.slot);
                }
                static_cast<void>(rendered_ring_.push(std::move(rf)));
            }
            any = true;
        }
        if (!running_.load(std::memory_order_relaxed)) {
            break;
        }
        if (!any) {
            Sleep(1);
        }
    }
}

}  // namespace vro