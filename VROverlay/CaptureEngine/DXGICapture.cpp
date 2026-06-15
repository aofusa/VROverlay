#include "CaptureEngine/DXGICapture.h"
#include "include/ThreadAffinity.h"

#include <d3d11.h>
#include <dxgi1_2.h>

namespace vro {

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
    frame_ring_.clear();
}

void DXGICapture::CaptureThreadProc(uint32_t monitor_index) {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    Microsoft::WRL::ComPtr<IDXGIOutput1> output1;

    if (FAILED(factory->EnumAdapters1(0, &adapter))) {
        running_ = false;
        return;
    }

    if (FAILED(adapter->EnumOutputs(monitor_index, &output))) {
        running_ = false;
        return;
    }
    if (FAILED(output.As(&output1))) {
        running_ = false;
        return;
    }

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(
            adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels, 2,
            D3D11_SDK_VERSION, &d3d11_device_, nullptr, &d3d11_ctx_))) {
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> dup;
    if (FAILED(output1->DuplicateOutput(d3d11_device_.Get(), &dup))) {
        running_ = false;
        return;
    }

    DXGI_OUTDUPL_DESC dup_desc{};
    dup->GetDesc(&dup_desc);
    const uint32_t width = dup_desc.ModeDesc.Width;
    const uint32_t height = dup_desc.ModeDesc.Height;

    while (running_.load(std::memory_order_relaxed)) {
        DXGI_OUTDUPL_FRAME_INFO fi{};
        Microsoft::WRL::ComPtr<IDXGIResource> res;
        const HRESULT hr = dup->AcquireNextFrame(16, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            continue;
        }
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            dup.Reset();
            output1->DuplicateOutput(d3d11_device_.Get(), &dup);
            continue;
        }
        if (FAILED(hr)) {
            continue;
        }

        Microsoft::WRL::ComPtr<ID3D12Resource> tex;
        if (device_.OpenSharedResourceFromDxgi(res.Get(), tex)) {
            CapturedFrame frame{
                .texture = tex,
                .present_time = static_cast<uint64_t>(fi.LastPresentTime.QuadPart),
                .width = width,
                .height = height};
            if (!frame_ring_.push(std::move(frame))) {
                CapturedFrame discard{};
                frame_ring_.pop(discard);
                frame_ring_.push(std::move(frame));
            }
        }
        dup->ReleaseFrame();
    }
}

}  // namespace vro