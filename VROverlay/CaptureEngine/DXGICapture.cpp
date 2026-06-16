#include "CaptureEngine/DXGICapture.h"
#include "UI/OverlayPointerDraw.h"
#include "UI/OverlayPointerStamp.h"
#include "GPU/BgraScaler.h"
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

bool CreateCaptureTextures(
    ID3D11Device* device,
    uint32_t width,
    uint32_t height,
    Microsoft::WRL::ComPtr<ID3D11Texture2D>& work,
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>, kDxgiStagingBufferCount>& staging) {
    D3D11_TEXTURE2D_DESC work_desc{};
    work_desc.Width = width;
    work_desc.Height = height;
    work_desc.MipLevels = 1;
    work_desc.ArraySize = 1;
    work_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    work_desc.SampleDesc.Count = 1;
    work_desc.Usage = D3D11_USAGE_DEFAULT;
    work_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&work_desc, nullptr, &work))) {
        return false;
    }

    D3D11_TEXTURE2D_DESC staging_desc = work_desc;
    staging_desc.Usage = D3D11_USAGE_STAGING;
    staging_desc.BindFlags = 0;
    staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (auto& tex : staging) {
        if (FAILED(device->CreateTexture2D(&staging_desc, nullptr, &tex))) {
            return false;
        }
    }
    return true;
}

}  // namespace

DXGICapture::DXGICapture(D3D12Device& device) : device_(device) {}

DXGICapture::~DXGICapture() {
    Stop();
}

void DXGICapture::SetPresentTarget(uint32_t width, uint32_t height) noexcept {
    present_width_ = width;
    present_height_ = height;
    scaled_pitch_ = bgra::RowPitch(width);
}

void DXGICapture::EnsureScaledBuffers() {
    if (present_width_ == 0 || present_height_ == 0) {
        return;
    }
    const size_t bytes = static_cast<size_t>(scaled_pitch_) * present_height_;
    for (auto& buffer : scaled_buffers_) {
        if (buffer.size() != bytes) {
            buffer.resize(bytes);
        }
    }
}

bool DXGICapture::BeginFrame(const std::atomic<bool>* cancel) {
    return bridge_.BeginD3D12Access(cancel);
}

void DXGICapture::FinishFrame() {
    bridge_.EndD3D12Access();
}

void DXGICapture::DiscardPendingFrame(const std::atomic<bool>* cancel) {
    bridge_.DiscardPendingFrame(cancel);
}

bool DXGICapture::CopyToLocalScratch(D3D12Device& device, const std::atomic<bool>* cancel) {
    return bridge_.CopySharedToLocal(device, cancel);
}

ID3D12Resource* DXGICapture::LocalScratch() const noexcept {
    return bridge_.LocalScratch();
}

bool DXGICapture::NeedsCpuPointerPath() const noexcept {
    return GlobalOverlayPointerStampState().HasAny(overlay_index_);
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
    for (auto& tex : staging_tex_) {
        tex.Reset();
    }
    for (auto& buffer : scaled_buffers_) {
        buffer.clear();
    }
    work_tex_.Reset();
    d3d11_ctx_.Reset();
    d3d11_device_.Reset();
    frame_ring_.clear();
}

bool DXGICapture::UploadScaledToPresent(
    ResourcePool& pool,
    uint32_t slot,
    uint8_t scaled_buffer,
    size_t overlay_index,
    float opacity,
    const std::atomic<bool>* cancel) {
    if (scaled_buffer >= kDxgiStagingBufferCount || present_width_ == 0 || present_height_ == 0) {
        return false;
    }
    auto& pixels = scaled_buffers_[scaled_buffer];
    if (pixels.empty()) {
        return false;
    }

    const auto& stamp_state = GlobalOverlayPointerStampState();
    float pointer_u = 0.0f;
    float pointer_v = 0.0f;
    if (stamp_state.Get(overlay_index, OverlayPointerSlot::Left, pointer_u, pointer_v)) {
        DrawPointerOnBGRA(
            pixels.data(),
            present_width_,
            present_height_,
            scaled_pitch_,
            pointer_u,
            pointer_v,
            0,
            165,
            255);
    }
    if (stamp_state.Get(overlay_index, OverlayPointerSlot::Right, pointer_u, pointer_v)) {
        DrawPointerOnBGRA(
            pixels.data(),
            present_width_,
            present_height_,
            scaled_pitch_,
            pointer_u,
            pointer_v);
    }

    return pool.UploadCpuBGRAToPresent(
        pixels.data(),
        present_width_,
        present_height_,
        scaled_pitch_,
        slot,
        opacity,
        cancel);
}

bool DXGICapture::CaptureFrameCpu(
    ID3D11Texture2D* src_tex,
    uint8_t write_idx,
    uint64_t present_time) noexcept {
    d3d11_ctx_->CopyResource(work_tex_.Get(), src_tex);
    d3d11_ctx_->CopyResource(staging_tex_[write_idx].Get(), work_tex_.Get());

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT map_hr =
        d3d11_ctx_->Map(staging_tex_[write_idx].Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(map_hr)) {
        return false;
    }

    if (capture_width_ == present_width_ && capture_height_ == present_height_) {
        bgra::ScaleNearest(
            static_cast<const uint8_t*>(mapped.pData),
            capture_width_,
            capture_height_,
            mapped.RowPitch,
            scaled_buffers_[write_idx].data(),
            present_width_,
            present_height_,
            scaled_pitch_,
            255);
    } else {
        bgra::ScaleLinear(
            static_cast<const uint8_t*>(mapped.pData),
            capture_width_,
            capture_height_,
            mapped.RowPitch,
            scaled_buffers_[write_idx].data(),
            present_width_,
            present_height_,
            scaled_pitch_,
            255);
    }
    d3d11_ctx_->Unmap(staging_tex_[write_idx].Get(), 0);

    CapturedFrame frame{
        .present_time = present_time,
        .width = present_width_,
        .height = present_height_,
        .scaled_buffer = write_idx,
        .gpu_frame = false};
    if (!frame_ring_.push(std::move(frame))) {
        CapturedFrame discard{};
        static_cast<void>(frame_ring_.pop(discard));
        static_cast<void>(frame_ring_.push(std::move(frame)));
    }
    return true;
}

bool DXGICapture::CaptureFrameGpu(ID3D11Texture2D* src_tex, uint64_t present_time) noexcept {
    if (!bridge_.CopyFrom(src_tex, &running_)) {
        return false;
    }

    CapturedFrame frame{
        .texture = bridge_.D3D12Texture(),
        .present_time = present_time,
        .width = capture_width_,
        .height = capture_height_,
        .gpu_frame = true};
    if (!frame_ring_.push(std::move(frame))) {
        CapturedFrame discard{};
        static_cast<void>(frame_ring_.pop(discard));
        static_cast<void>(frame_ring_.push(std::move(frame)));
    }
    return true;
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
    capture_width_ = dup_desc.ModeDesc.Width;
    capture_height_ = dup_desc.ModeDesc.Height;
    use_gpu_bridge_ =
        present_width_ == capture_width_ && present_height_ == capture_height_ &&
        bridge_.EnsureSize(
            device_, d3d11_device_.Get(), d3d11_ctx_.Get(), capture_width_, capture_height_);

    log::Info(
        "DXGI capture: started %ux%u on monitor %u (present target %ux%u, path=%s)",
        capture_width_,
        capture_height_,
        monitor_index,
        present_width_,
        present_height_,
        use_gpu_bridge_ ? "gpu_bridge" : "cpu_readback");

    if (!CreateCaptureTextures(
            d3d11_device_.Get(), capture_width_, capture_height_, work_tex_, staging_tex_)) {
        log::Error("DXGI capture: staging texture initialization failed");
        running_ = false;
        return;
    }
    EnsureScaledBuffers();

    uint64_t frames_copied = 0;
    uint64_t frames_failed = 0;
    uint64_t frames_map_failed = 0;
    uint32_t gpu_bridge_fail_streak = 0;

    while (running_.load(std::memory_order_relaxed)) {
        DXGI_OUTDUPL_FRAME_INFO fi{};
        Microsoft::WRL::ComPtr<IDXGIResource> res;
        const HRESULT hr = dup->AcquireNextFrame(8, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            Sleep(1);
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

        if (present_width_ == 0 || present_height_ == 0) {
            dup->ReleaseFrame();
            continue;
        }

        const uint64_t present_time = static_cast<uint64_t>(fi.LastPresentTime.QuadPart);

        const bool use_cpu_this_frame = !use_gpu_bridge_ || NeedsCpuPointerPath();
        bool captured = false;
        if (use_cpu_this_frame) {
            const uint8_t write_idx = staging_write_idx_;
            captured = CaptureFrameCpu(src_tex.Get(), write_idx, present_time);
            if (captured) {
                staging_write_idx_ =
                    static_cast<uint8_t>((staging_write_idx_ + 1) % kDxgiStagingBufferCount);
            } else {
                ++frames_map_failed;
            }
        } else if (!bridge_.CanAcceptCapture()) {
            captured = false;
        } else {
            captured = CaptureFrameGpu(src_tex.Get(), present_time);
            if (!captured) {
                ++gpu_bridge_fail_streak;
                if (gpu_bridge_fail_streak >= 3) {
                    log::Warn(
                        "DXGI capture: disabling gpu_bridge after repeated bridge failures; "
                        "using cpu_readback");
                    use_gpu_bridge_ = false;
                    bridge_.Shutdown();
                    gpu_bridge_fail_streak = 0;
                    const uint8_t write_idx = staging_write_idx_;
                    captured = CaptureFrameCpu(src_tex.Get(), write_idx, present_time);
                    if (captured) {
                        staging_write_idx_ =
                            static_cast<uint8_t>((staging_write_idx_ + 1) % kDxgiStagingBufferCount);
                    }
                }
            } else {
                gpu_bridge_fail_streak = 0;
            }
        }

        if (captured) {
            ++frames_copied;
            if (frames_copied == 1) {
                log::Info(
                    "DXGI capture: first frame ready (%s)",
                    use_cpu_this_frame ? "cpu_readback" : "gpu_bridge");
            }
        }

        dup->ReleaseFrame();
    }

    if (frames_copied == 0) {
        log::Warn("DXGI capture: thread exiting with zero successful frames");
    }
}

}  // namespace vro