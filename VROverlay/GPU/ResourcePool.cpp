#include "GPU/ResourcePool.h"

#include <d3d12.h>
#include "D3D12MemAlloc.h"

namespace vro {

ResourcePool::ResourcePool(D3D12Device& device) : device_(device) {}

bool ResourcePool::Initialize(uint32_t width, uint32_t height) {
    Shutdown();
    width_ = width;
    height_ = height;

    auto* allocator = device_.Allocator();
    if (!allocator) {
        return false;
    }

    for (size_t i = 0; i < FRAME_LATENCY; ++i) {
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12MA::ALLOCATION_DESC alloc_desc{};
        alloc_desc.HeapType = D3D12_HEAP_TYPE_DEFAULT;

        ID3D12Resource* tex = nullptr;
        D3D12MA::Allocation* alloc = nullptr;
        if (FAILED(allocator->CreateResource(
                &alloc_desc, &desc, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                nullptr, &alloc, IID_PPV_ARGS(&tex)))) {
            return false;
        }
        output_textures_[i].Attach(tex);
        output_allocs_[i] = alloc;
        slot_free_[i] = true;
    }
    return true;
}

void ResourcePool::Shutdown() {
    for (size_t i = 0; i < FRAME_LATENCY; ++i) {
        output_textures_[i].Reset();
        if (output_allocs_[i]) {
            output_allocs_[i]->Release();
            output_allocs_[i] = nullptr;
        }
        slot_free_[i] = false;
    }
}

ProcessedFrame ResourcePool::AcquireOutputSlot() {
    for (size_t i = 0; i < FRAME_LATENCY; ++i) {
        const uint32_t slot = (next_slot_ + static_cast<uint32_t>(i)) % FRAME_LATENCY;
        if (slot_free_[slot]) {
            slot_free_[slot] = false;
            next_slot_ = (slot + 1) % FRAME_LATENCY;
            return ProcessedFrame{
                .texture = output_textures_[slot],
                .allocation = output_allocs_[slot],
                .width = width_,
                .height = height_,
                .slot = slot};
        }
    }
    return {};
}

void ResourcePool::ReleaseSlot(uint32_t slot) {
    if (slot < FRAME_LATENCY) {
        slot_free_[slot] = true;
    }
}

ID3D12Resource* ResourcePool::GetOutputTexture(uint32_t slot) const noexcept {
    if (slot >= FRAME_LATENCY) {
        return nullptr;
    }
    return output_textures_[slot].Get();
}

}  // namespace vro