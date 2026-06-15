#include "CaptureEngine/CaptureRouter.h"
#include "include/ConsoleLog.h"
#include "include/ThreadAffinity.h"

#include <algorithm>

namespace vro {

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
                got = o.dxgi->FrameBuffer().pop(captured);
            } else if (o.wgc) {
                got = o.wgc->FrameBuffer().pop(captured);
            }
            if (!got || !captured.texture) {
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

            auto finish_capture = [&] {
                if (o.dxgi) {
                    o.dxgi->FinishFrame();
                } else if (o.wgc) {
                    o.wgc->FinishFrame();
                }
            };

            bool bridge_ready = true;
            if (o.dxgi) {
                bridge_ready = o.dxgi->BeginFrame();
            } else if (o.wgc) {
                bridge_ready = o.wgc->BeginFrame();
            }
            if (!bridge_ready) {
                static bool logged = false;
                if (!logged) {
                    log::Warn("Capture router: BeginFrame failed");
                    logged = true;
                }
                if (o.dxgi) {
                    o.dxgi->DiscardPendingFrame();
                } else if (o.wgc) {
                    o.wgc->DiscardPendingFrame();
                }
                continue;
            }

            bool copied_local = false;
            ID3D12Resource* scratch = nullptr;
            if (o.dxgi) {
                copied_local = o.dxgi->CopyToLocalScratch(device_);
                scratch = o.dxgi->LocalScratch();
            } else if (o.wgc) {
                copied_local = o.wgc->CopyToLocalScratch(device_);
                scratch = o.wgc->LocalScratch();
            }
            finish_capture();

            if (!copied_local || !scratch) {
                static bool logged = false;
                if (!logged) {
                    log::Warn("Capture router: shared-to-local copy failed");
                    logged = true;
                }
                continue;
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

            if (!pool_.CopyScratchToPresent(
                    scratch, captured.width, captured.height, slot.slot)) {
                static bool logged = false;
                if (!logged) {
                    log::Warn("Capture router: scratch-to-present copy failed");
                    logged = true;
                }
                pool_.ReleaseSlot(slot.slot);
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
                rendered_ring_.pop(discard);
                if (discard.processed.slot < FRAME_LATENCY) {
                    pool_.ReleaseSlot(discard.processed.slot);
                }
                rendered_ring_.push(std::move(rf));
            }
            any = true;
        }
        if (!any) {
            Sleep(1);
        }
    }
}

}  // namespace vro