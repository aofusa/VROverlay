#include "GPU/D3D11SharedBridge.h"
#include "include/ConsoleLog.h"

#include <dxgi1_2.h>

namespace vro {
namespace {

constexpr DWORD kKeyedMutexWaitMs = 50;

bool AcquireKeyedMutex(
    IDXGIKeyedMutex* mutex,
    UINT64 key,
    const std::atomic<bool>* cancel) {
    for (;;) {
        if (cancel && !cancel->load(std::memory_order_relaxed)) {
            return false;
        }
        const HRESULT hr = mutex->AcquireSync(key, kKeyedMutexWaitMs);
        if (SUCCEEDED(hr)) {
            return true;
        }
        if (hr == static_cast<HRESULT>(WAIT_TIMEOUT)) {
            continue;
        }
        log::Warn("D3D11SharedBridge: AcquireSync(%llu) failed (0x%08lX)", key, hr);
        return false;
    }
}

bool WaitForFenceValue(
    ID3D12Fence* fence,
    uint64_t value,
    HANDLE event,
    const std::atomic<bool>* cancel) {
    if (!fence || fence->GetCompletedValue() >= value) {
        return true;
    }
    if (!fence->SetEventOnCompletion(value, event)) {
        return false;
    }
    for (;;) {
        if (cancel && !cancel->load(std::memory_order_relaxed)) {
            return false;
        }
        const DWORD wait = WaitForSingleObject(event, kKeyedMutexWaitMs);
        if (wait == WAIT_OBJECT_0) {
            return true;
        }
        if (wait != WAIT_TIMEOUT) {
            return false;
        }
    }
}

void Transition(
    ID3D12GraphicsCommandList* cmd,
    ID3D12Resource* res,
    D3D12_RESOURCE_STATES before,
    D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = res;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    cmd->ResourceBarrier(1, &barrier);
}

}  // namespace

void D3D11SharedBridge::MarkD3D12Consumed() noexcept {
    d3d12_consumed_.store(true, std::memory_order_release);
}

bool D3D11SharedBridge::WaitForD3D11Copy(const std::atomic<bool>* cancel) {
    if (!d3d11_ctx_ || !copy_done_query_) {
        return false;
    }

    d3d11_ctx_->End(copy_done_query_.Get());
    for (;;) {
        if (cancel && !cancel->load(std::memory_order_relaxed)) {
            return false;
        }
        const HRESULT hr = d3d11_ctx_->GetData(copy_done_query_.Get(), nullptr, 0, 0);
        if (hr == S_OK) {
            return true;
        }
        if (hr != S_FALSE) {
            return false;
        }
        Sleep(0);
    }
}

bool D3D11SharedBridge::EnsureSize(
    D3D12Device& device,
    ID3D11Device* d3d11,
    ID3D11DeviceContext* d3d11_ctx,
    uint32_t width,
    uint32_t height) {
    if (!d3d11 || !d3d11_ctx || width == 0 || height == 0) {
        return false;
    }
    if (d3d11_ && width_ == width && height_ == height) {
        device_ = &device;
        return true;
    }
    Shutdown();
    device_ = &device;
    return CreateSharedResources(device, d3d11, d3d11_ctx, width, height);
}

void D3D11SharedBridge::Shutdown() {
    EndD3D12Access();
    if (direct_event_) {
        CloseHandle(direct_event_);
        direct_event_ = nullptr;
    }
    direct_fence_.Reset();
    direct_list_.Reset();
    direct_alloc_.Reset();
    d3d11_mutex_.Reset();
    d3d12_mutex_.Reset();
    copy_done_query_.Reset();
    scratch_.Reset();
    d3d12_.Reset();
    d3d11_.Reset();
    d3d11_ctx_.Reset();
    d3d11_device_.Reset();
    width_ = 0;
    height_ = 0;
    device_ = nullptr;
    direct_fence_value_ = 0;
    MarkD3D12Consumed();
}

bool D3D11SharedBridge::CreateSharedResources(
    D3D12Device& device,
    ID3D11Device* d3d11,
    ID3D11DeviceContext* d3d11_ctx,
    uint32_t width,
    uint32_t height) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;

    if (FAILED(d3d11->CreateTexture2D(&desc, nullptr, &d3d11_))) {
        log::Error("D3D11SharedBridge: failed to create shared D3D11 texture (%ux%u)", width, height);
        return false;
    }

    HANDLE shared_handle = nullptr;
    bool close_handle = false;

    Microsoft::WRL::ComPtr<IDXGIResource1> dxgi1;
    if (SUCCEEDED(d3d11_.As(&dxgi1)) &&
        SUCCEEDED(dxgi1->CreateSharedHandle(
            nullptr,
            DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
            nullptr,
            &shared_handle)) &&
        shared_handle) {
        close_handle = true;
    } else {
        Microsoft::WRL::ComPtr<IDXGIResource> dxgi_resource;
        if (FAILED(d3d11_.As(&dxgi_resource)) ||
            FAILED(dxgi_resource->GetSharedHandle(&shared_handle)) || !shared_handle) {
            log::Error("D3D11SharedBridge: shared texture handle unavailable");
            return false;
        }
    }

    const HRESULT open_hr =
        device.Device()->OpenSharedHandle(shared_handle, IID_PPV_ARGS(&d3d12_));
    if (close_handle) {
        CloseHandle(shared_handle);
    }
    if (FAILED(open_hr)) {
        log::Error("D3D11SharedBridge: OpenSharedHandle on D3D12 failed (0x%08lX)", open_hr);
        return false;
    }

    if (FAILED(d3d11_.As(&d3d11_mutex_))) {
        log::Error("D3D11SharedBridge: failed to query D3D11 keyed mutex");
        return false;
    }
    if (FAILED(d3d12_.As(&d3d12_mutex_))) {
        log::Warn(
            "D3D11SharedBridge: D3D12 keyed mutex unavailable; using D3D11-side sync only");
        d3d12_mutex_.Reset();
    }

    D3D11_QUERY_DESC query_desc{};
    query_desc.Query = D3D11_QUERY_EVENT;
    if (FAILED(d3d11->CreateQuery(&query_desc, &copy_done_query_))) {
        log::Error("D3D11SharedBridge: failed to create D3D11 copy event query");
        return false;
    }

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC scratch_desc{};
    scratch_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    scratch_desc.Width = width;
    scratch_desc.Height = height;
    scratch_desc.DepthOrArraySize = 1;
    scratch_desc.MipLevels = 1;
    scratch_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scratch_desc.SampleDesc.Count = 1;
    scratch_desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    if (FAILED(device.Device()->CreateCommittedResource(
            &heap, D3D12_HEAP_FLAG_NONE, &scratch_desc, D3D12_RESOURCE_STATE_COMMON,
            nullptr, IID_PPV_ARGS(&scratch_)))) {
        log::Error("D3D11SharedBridge: failed to create local scratch texture (%ux%u)", width, height);
        return false;
    }

    d3d11_device_ = d3d11;
    d3d11_ctx_ = d3d11_ctx;
    width_ = width;
    height_ = height;
    MarkD3D12Consumed();
    log::Info("D3D11SharedBridge: shared texture ready (%ux%u)", width, height);
    return true;
}

bool D3D11SharedBridge::EnsureDirectCopyContext(D3D12Device& device) {
    if (direct_list_) {
        return true;
    }
    auto* d3d = device.Device();
    if (FAILED(d3d->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&direct_alloc_)))) {
        return false;
    }
    if (FAILED(d3d->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT, direct_alloc_.Get(), nullptr,
            IID_PPV_ARGS(&direct_list_)))) {
        return false;
    }
    direct_list_->Close();
    if (FAILED(d3d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&direct_fence_)))) {
        return false;
    }
    direct_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return direct_event_ != nullptr;
}

bool D3D11SharedBridge::CopyFrom(ID3D11Texture2D* src, const std::atomic<bool>* cancel) {
    if (!src || !d3d11_ || !d3d11_ctx_ || !d3d11_mutex_ || !d3d12_) {
        return false;
    }
    if (!d3d12_consumed_.load(std::memory_order_acquire)) {
        return false;
    }

    if (!AcquireKeyedMutex(d3d11_mutex_.Get(), 0, cancel)) {
        return false;
    }

    d3d11_ctx_->CopyResource(d3d11_.Get(), src);
    if (!WaitForD3D11Copy(cancel)) {
        d3d11_mutex_->ReleaseSync(0);
        return false;
    }

    const HRESULT release = d3d11_mutex_->ReleaseSync(1);
    if (FAILED(release)) {
        log::Warn("D3D11SharedBridge: ReleaseSync(1) failed (0x%08lX)", release);
        d3d11_mutex_->ReleaseSync(0);
        return false;
    }

    d3d12_consumed_.store(false, std::memory_order_release);
    return true;
}

bool D3D11SharedBridge::BeginD3D12Access(const std::atomic<bool>* cancel) {
    if (!d3d12_ || d3d12_acquired_) {
        return false;
    }
    if (d3d12_consumed_.load(std::memory_order_acquire)) {
        return false;
    }

    if (!d3d12_mutex_) {
        d3d12_acquired_ = true;
        return true;
    }

    if (!AcquireKeyedMutex(d3d12_mutex_.Get(), 1, cancel)) {
        return false;
    }

    d3d12_acquired_ = true;
    return true;
}

void D3D11SharedBridge::EndD3D12Access() {
    if (!d3d12_acquired_) {
        return;
    }
    if (d3d12_mutex_) {
        const HRESULT release = d3d12_mutex_->ReleaseSync(0);
        if (FAILED(release)) {
            log::Warn("D3D11SharedBridge: ReleaseSync(0) failed (0x%08lX)", release);
        }
    }
    d3d12_acquired_ = false;
    MarkD3D12Consumed();
}

void D3D11SharedBridge::DiscardPendingFrame(const std::atomic<bool>* cancel) {
    if (d3d12_acquired_) {
        EndD3D12Access();
        return;
    }
    if (!d3d12_mutex_) {
        MarkD3D12Consumed();
        return;
    }
    if (!AcquireKeyedMutex(d3d12_mutex_.Get(), 1, cancel)) {
        MarkD3D12Consumed();
        return;
    }
    d3d12_mutex_->ReleaseSync(0);
    MarkD3D12Consumed();
}

bool D3D11SharedBridge::CopySharedToLocal(D3D12Device& device, const std::atomic<bool>* cancel) {
    if (!d3d12_acquired_ || !d3d12_ || !scratch_ || width_ == 0 || height_ == 0) {
        return false;
    }
    if (!EnsureDirectCopyContext(device)) {
        log::Error("D3D11SharedBridge: direct copy context initialization failed");
        return false;
    }

    direct_alloc_->Reset();
    direct_list_->Reset(direct_alloc_.Get(), nullptr);
    Transition(direct_list_.Get(), scratch_.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST);

    D3D12_TEXTURE_COPY_LOCATION src_loc{.pResource = d3d12_.Get(), .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, .SubresourceIndex = 0};
    D3D12_TEXTURE_COPY_LOCATION dst_loc{.pResource = scratch_.Get(), .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, .SubresourceIndex = 0};
    D3D12_BOX box{};
    box.right = width_;
    box.bottom = height_;
    box.back = 1;
    direct_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, &box);

    Transition(direct_list_.Get(), scratch_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON);
    direct_list_->Close();

    ID3D12CommandList* lists[] = {direct_list_.Get()};
    device.DirectQueue()->ExecuteCommandLists(1, lists);

    ++direct_fence_value_;
    device.DirectQueue()->Signal(direct_fence_.Get(), direct_fence_value_);
    return WaitForFenceValue(direct_fence_.Get(), direct_fence_value_, direct_event_, cancel);
}

}  // namespace vro