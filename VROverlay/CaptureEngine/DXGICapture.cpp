#include "CaptureEngine/DXGICapture.h"
#include "include/ConsoleLog.h"
#include "include/ThreadAffinity.h"

#include <d3d11.h>
#include <dxgi1_2.h>

namespace vro {
namespace {

bool AdaptersMatch(const DXGI_ADAPTER_DESC1& desc, const LUID& target) {
    return desc.AdapterLuid.LowPart == target.LowPart &&
           desc.AdapterLuid.HighPart == target.HighPart;
}

}  // namespace

DXGICapture::DXGICapture(D3D12Device& device) : device_(device) {}

DXGICapture::~DXGICapture() {
    Stop();
}

bool DXGICapture::Start(uint32_t monitor_index) {
    if (running_.exchange(true)) {
        return true;
    }
    thread_ = std::thread(&DXGICapture::CaptureThreadProc, this, monitor_index);
    return true;
}

void DXGICapture::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    FinishFrame();
    bridge_.Shutdown();
    frame_ring_.clear();
}

bool DXGICapture::BeginFrame() {
    return bridge_.BeginD3D12Access();
}

void DXGICapture::FinishFrame() {
    bridge_.EndD3D12Access();
}

void DXGICapture::DiscardPendingFrame() {
    bridge_.DiscardPendingFrame();
}

bool DXGICapture::CopyToLocalScratch(D3D12Device& device) {
    return bridge_.CopySharedToLocal(device);
}

ID3D12Resource* DXGICapture::LocalScratch() const noexcept {
    return bridge_.LocalScratch();
}

void DXGICapture::CaptureThreadProc(uint32_t monitor_index) {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        log::Error("DXGI capture: CreateDXGIFactory1 failed");
        running_ = false;
        return;
    }

    const LUID target_luid = device_.AdapterLuid();
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (AdaptersMatch(desc, target_luid)) {
            log::InfoW(L"DXGI capture: using adapter %s", desc.Description);
            break;
        }
        adapter.Reset();
    }
    if (!adapter) {
        log::Error("DXGI capture: no adapter matches D3D12 device LUID");
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    Microsoft::WRL::ComPtr<IDXGIOutput1> output1;
    if (FAILED(adapter->EnumOutputs(monitor_index, &output))) {
        log::Error("DXGI capture: monitor index %u not found", monitor_index);
        running_ = false;
        return;
    }
    if (FAILED(output.As(&output1))) {
        log::Error("DXGI capture: IDXGIOutput1 unavailable");
        running_ = false;
        return;
    }

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(
            adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels, 2,
            D3D11_SDK_VERSION, &d3d11_device_, nullptr, &d3d11_ctx_))) {
        log::Error("DXGI capture: D3D11CreateDevice failed");
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> dup;
    if (FAILED(output1->DuplicateOutput(d3d11_device_.Get(), &dup))) {
        log::Error("DXGI capture: DuplicateOutput failed (monitor may be in use or protected)");
        running_ = false;
        return;
    }

    DXGI_OUTDUPL_DESC dup_desc{};
    dup->GetDesc(&dup_desc);
    const uint32_t width = dup_desc.ModeDesc.Width;
    const uint32_t height = dup_desc.ModeDesc.Height;
    log::Info("DXGI capture: started %ux%u on monitor %u", width, height, monitor_index);

    if (!bridge_.EnsureSize(device_, d3d11_device_.Get(), d3d11_ctx_.Get(), width, height)) {
        log::Error("DXGI capture: shared bridge initialization failed");
        running_ = false;
        return;
    }

    uint64_t frames_copied = 0;
    uint64_t frames_failed = 0;

    while (running_.load(std::memory_order_relaxed)) {
        DXGI_OUTDUPL_FRAME_INFO fi{};
        Microsoft::WRL::ComPtr<IDXGIResource> res;
        const HRESULT hr = dup->AcquireNextFrame(16, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            continue;
        }
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            log::Warn("DXGI capture: access lost, re-acquiring duplication");
            dup.Reset();
            if (FAILED(output1->DuplicateOutput(d3d11_device_.Get(), &dup))) {
                log::Error("DXGI capture: failed to re-acquire duplication");
                break;
            }
            continue;
        }
        if (FAILED(hr)) {
            ++frames_failed;
            if (frames_failed == 1) {
                log::Warn("DXGI capture: AcquireNextFrame failed (0x%08lX)", hr);
            }
            continue;
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> src_tex;
        if (FAILED(res.As(&src_tex))) {
            dup->ReleaseFrame();
            continue;
        }

        if (bridge_.CopyFrom(src_tex.Get())) {
            CapturedFrame frame{
                .texture = bridge_.D3D12Texture(),
                .present_time = static_cast<uint64_t>(fi.LastPresentTime.QuadPart),
                .width = width,
                .height = height};
            if (!frame_ring_.push(std::move(frame))) {
                CapturedFrame discard{};
                frame_ring_.pop(discard);
                frame_ring_.push(std::move(frame));
            }
            ++frames_copied;
            if (frames_copied == 1) {
                log::Info("DXGI capture: first frame bridged to D3D12");
            }
        } else {
            ++frames_failed;
            if (frames_failed == 1) {
                log::Warn("DXGI capture: D3D11->D3D12 bridge copy failed");
            }
        }

        dup->ReleaseFrame();
    }

    if (frames_copied == 0) {
        log::Warn("DXGI capture: thread exiting with zero successful frames");
    }
}

}  // namespace vro