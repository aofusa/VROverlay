#include "GPU/D3D12Device.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include "D3D12MemAlloc.h"

using Microsoft::WRL::ComPtr;

namespace vro {

D3D12Device::~D3D12Device() {
    Shutdown();
}

bool D3D12Device::Initialize() {
    UINT factory_flags = 0;
#ifdef _DEBUG
    ComPtr<ID3D12Debug> debug;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
        debug->EnableDebugLayer();
        factory_flags |= DXGI_CREATE_FACTORY_DEBUG;
    }
#endif

    ComPtr<IDXGIFactory6> factory;
    if (FAILED(CreateDXGIFactory2(factory_flags, IID_PPV_ARGS(&factory)))) {
        return false;
    }

    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            continue;
        }
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_2, IID_PPV_ARGS(&device_)))) {
            adapter_ = adapter;
            adapter_desc_ = desc;
            break;
        }
        adapter.Reset();
    }
    if (!device_) {
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC direct_desc{};
    direct_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    direct_desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    if (FAILED(device_->CreateCommandQueue(&direct_desc, IID_PPV_ARGS(&direct_queue_)))) {
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC compute_desc{};
    compute_desc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    if (FAILED(device_->CreateCommandQueue(&compute_desc, IID_PPV_ARGS(&compute_queue_)))) {
        return false;
    }

    D3D12MA::ALLOCATOR_DESC alloc_desc{};
    alloc_desc.pDevice = device_.Get();
    alloc_desc.pAdapter = adapter_.Get();
    if (FAILED(D3D12MA::CreateAllocator(&alloc_desc, &allocator_))) {
        return false;
    }
    return true;
}

void D3D12Device::Shutdown() {
    if (allocator_) {
        allocator_->Release();
        allocator_ = nullptr;
    }
    compute_queue_.Reset();
    direct_queue_.Reset();
    device_.Reset();
    adapter_.Reset();
}

bool D3D12Device::OpenSharedResourceFromDxgi(
    IDXGIResource* resource,
    ComPtr<ID3D12Resource>& out) const {
    if (!resource) {
        return false;
    }
    HANDLE shared = nullptr;
    if (FAILED(resource->GetSharedHandle(&shared)) || !shared) {
        return false;
    }
    return SUCCEEDED(device_->OpenSharedHandle(shared, IID_PPV_ARGS(&out)));
}

}  // namespace vro