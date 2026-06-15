#include "GPU/D3D11SharedBridge.h"
#include "include/ConsoleLog.h"

#include <dxgi1_2.h>

namespace vro {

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
    mutex_.Reset();
    d3d12_.Reset();
    d3d11_.Reset();
    d3d11_ctx_.Reset();
    width_ = 0;
    height_ = 0;
    device_ = nullptr;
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

    if (FAILED(d3d12_.As(&mutex_)) && FAILED(d3d11_.As(&mutex_))) {
        log::Error("D3D11SharedBridge: failed to query IDXGIKeyedMutex");
        return false;
    }

    d3d11_ctx_ = d3d11_ctx;
    width_ = width;
    height_ = height;
    log::Info("D3D11SharedBridge: shared texture ready (%ux%u)", width, height);
    return true;
}

bool D3D11SharedBridge::CopyFrom(ID3D11Texture2D* src) {
    if (!src || !d3d11_ || !d3d11_ctx_ || !mutex_ || !d3d12_) {
        return false;
    }

    const HRESULT acquire = mutex_->AcquireSync(0, INFINITE);
    if (FAILED(acquire)) {
        static bool logged = false;
        if (!logged) {
            log::Warn("D3D11SharedBridge: AcquireSync(0) failed (0x%08lX)", acquire);
            logged = true;
        }
        return false;
    }

    d3d11_ctx_->CopyResource(d3d11_.Get(), src);

    const HRESULT release = mutex_->ReleaseSync(1);
    if (FAILED(release)) {
        static bool logged = false;
        if (!logged) {
            log::Warn("D3D11SharedBridge: ReleaseSync(1) failed (0x%08lX)", release);
            logged = true;
        }
        return false;
    }

    return true;
}

bool D3D11SharedBridge::BeginD3D12Access() {
    if (!mutex_ || d3d12_acquired_) {
        return false;
    }

    const HRESULT acquire = mutex_->AcquireSync(1, INFINITE);
    if (FAILED(acquire)) {
        static bool logged = false;
        if (!logged) {
            log::Warn("D3D11SharedBridge: AcquireSync(1) failed (0x%08lX)", acquire);
            logged = true;
        }
        return false;
    }

    d3d12_acquired_ = true;
    return true;
}

void D3D11SharedBridge::EndD3D12Access() {
    if (!d3d12_acquired_ || !mutex_) {
        return;
    }
    mutex_->ReleaseSync(0);
    d3d12_acquired_ = false;
}

}  // namespace vro