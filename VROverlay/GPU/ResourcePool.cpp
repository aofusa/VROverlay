#include "GPU/ResourcePool.h"

#include <algorithm>
#include <d3d12.h>
#include "D3D12MemAlloc.h"

namespace vro {
namespace {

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

ResourcePool::ResourcePool(D3D12Device& device) : device_(device) {}

bool ResourcePool::Initialize(uint32_t width, uint32_t height) {
    Shutdown();
    width_ = width;
    height_ = height;

    auto* allocator = device_.Allocator();
    if (!allocator) {
        return false;
    }

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;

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
                &alloc_desc, &desc, D3D12_RESOURCE_STATE_COMMON,
                nullptr, &alloc, IID_PPV_ARGS(&tex)))) {
            return false;
        }
        output_textures_[i].Attach(tex);
        output_allocs_[i] = alloc;

        D3D12_RESOURCE_DESC present_desc = desc;
        present_desc.Flags = D3D12_RESOURCE_FLAG_NONE;
        if (FAILED(device_.Device()->CreateCommittedResource(
                &heap, D3D12_HEAP_FLAG_NONE, &present_desc, D3D12_RESOURCE_STATE_COMMON,
                nullptr, IID_PPV_ARGS(&present_textures_[i])))) {
            return false;
        }

        slot_free_[i] = true;
    }
    return true;
}

void ResourcePool::Shutdown() {
    if (direct_event_) {
        CloseHandle(direct_event_);
        direct_event_ = nullptr;
    }
    direct_fence_.Reset();
    direct_list_.Reset();
    direct_alloc_.Reset();
    direct_fence_value_ = 0;

    for (size_t i = 0; i < FRAME_LATENCY; ++i) {
        output_textures_[i].Reset();
        present_textures_[i].Reset();
        if (output_allocs_[i]) {
            output_allocs_[i]->Release();
            output_allocs_[i] = nullptr;
        }
        slot_free_[i] = false;
    }
}

bool ResourcePool::EnsureDirectCopyContext() {
    if (direct_list_) {
        return true;
    }
    auto* d3d = device_.Device();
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

ProcessedFrame ResourcePool::AcquireOutputSlot() {
    for (size_t i = 0; i < FRAME_LATENCY; ++i) {
        const uint32_t slot = (next_slot_ + static_cast<uint32_t>(i)) % FRAME_LATENCY;
        if (slot_free_[slot]) {
            slot_free_[slot] = false;
            next_slot_ = (slot + 1) % FRAME_LATENCY;
            return ProcessedFrame{
                .texture = output_textures_[slot],
                .present = present_textures_[slot],
                .allocation = output_allocs_[slot],
                .width = width_,
                .height = height_,
                .slot = slot};
        }
    }
    return {};
}

bool ResourcePool::CopyScratchToPresent(
    ID3D12Resource* scratch,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t slot) {
    if (!scratch || slot >= FRAME_LATENCY || !present_textures_[slot]) {
        return false;
    }
    if (!EnsureDirectCopyContext()) {
        return false;
    }

    const uint32_t copy_w = (std::min)(src_width, width_);
    const uint32_t copy_h = (std::min)(src_height, height_);
    if (copy_w == 0 || copy_h == 0) {
        return false;
    }

    direct_alloc_->Reset();
    direct_list_->Reset(direct_alloc_.Get(), nullptr);
    Transition(
        direct_list_.Get(),
        scratch,
        D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_COPY_SOURCE);
    Transition(
        direct_list_.Get(),
        present_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_COPY_DEST);

    D3D12_TEXTURE_COPY_LOCATION src_loc{
        .pResource = scratch,
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};
    D3D12_TEXTURE_COPY_LOCATION dst_loc{
        .pResource = present_textures_[slot].Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};
    D3D12_BOX box{};
    box.right = copy_w;
    box.bottom = copy_h;
    box.back = 1;
    direct_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, &box);

    Transition(
        direct_list_.Get(),
        scratch,
        D3D12_RESOURCE_STATE_COPY_SOURCE,
        D3D12_RESOURCE_STATE_COMMON);
    Transition(
        direct_list_.Get(),
        present_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COPY_DEST,
        D3D12_RESOURCE_STATE_COMMON);
    direct_list_->Close();

    ID3D12CommandList* lists[] = {direct_list_.Get()};
    device_.DirectQueue()->ExecuteCommandLists(1, lists);

    ++direct_fence_value_;
    device_.DirectQueue()->Signal(direct_fence_.Get(), direct_fence_value_);
    if (direct_fence_->GetCompletedValue() < direct_fence_value_) {
        direct_fence_->SetEventOnCompletion(direct_fence_value_, direct_event_);
        WaitForSingleObject(direct_event_, INFINITE);
    }
    return true;
}

bool ResourcePool::FinalizeSlotForPresent(uint32_t slot) {
    if (slot >= FRAME_LATENCY || !output_textures_[slot] || !present_textures_[slot]) {
        return false;
    }
    if (!EnsureDirectCopyContext()) {
        return false;
    }

    direct_alloc_->Reset();
    direct_list_->Reset(direct_alloc_.Get(), nullptr);
    Transition(
        direct_list_.Get(),
        output_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_COPY_SOURCE);
    Transition(
        direct_list_.Get(),
        present_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_COPY_DEST);

    D3D12_TEXTURE_COPY_LOCATION src_loc{
        .pResource = output_textures_[slot].Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};
    D3D12_TEXTURE_COPY_LOCATION dst_loc{
        .pResource = present_textures_[slot].Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};
    D3D12_BOX box{};
    box.right = width_;
    box.bottom = height_;
    box.back = 1;
    direct_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, &box);

    Transition(
        direct_list_.Get(),
        output_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COPY_SOURCE,
        D3D12_RESOURCE_STATE_COMMON);
    Transition(
        direct_list_.Get(),
        present_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COPY_DEST,
        D3D12_RESOURCE_STATE_COMMON);
    direct_list_->Close();

    ID3D12CommandList* lists[] = {direct_list_.Get()};
    device_.DirectQueue()->ExecuteCommandLists(1, lists);

    ++direct_fence_value_;
    device_.DirectQueue()->Signal(direct_fence_.Get(), direct_fence_value_);
    if (direct_fence_->GetCompletedValue() < direct_fence_value_) {
        direct_fence_->SetEventOnCompletion(direct_fence_value_, direct_event_);
        WaitForSingleObject(direct_event_, INFINITE);
    }
    return true;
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

ID3D12Resource* ResourcePool::GetPresentTexture(uint32_t slot) const noexcept {
    if (slot >= FRAME_LATENCY) {
        return nullptr;
    }
    return present_textures_[slot].Get();
}

}  // namespace vro