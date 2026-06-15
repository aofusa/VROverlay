#include "GPU/ResourcePool.h"

#include <algorithm>
#include <cstring>
#include <d3d12.h>
#include <immintrin.h>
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
    if (upload_mapped_) {
        upload_buffer_->Unmap(0, nullptr);
        upload_mapped_ = nullptr;
    }
    upload_buffer_.Reset();
    upload_row_pitch_ = 0;
    upload_size_ = 0;

    if (direct_event_) {
        CloseHandle(direct_event_);
        direct_event_ = nullptr;
    }
    direct_fence_.Reset();
    direct_list_.Reset();
    direct_alloc_.Reset();
    direct_fence_value_ = 0;
    slot_present_fence_.fill(0);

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

bool ResourcePool::WaitForGpu(uint64_t value, const std::atomic<bool>* cancel) {
    if (direct_fence_->GetCompletedValue() >= value) {
        return true;
    }
    while (direct_fence_->GetCompletedValue() < value) {
        direct_fence_->SetEventOnCompletion(value, direct_event_);
        const DWORD wait = WaitForSingleObject(direct_event_, 100);
        if (wait == WAIT_OBJECT_0) {
            return true;
        }
        if (cancel && !cancel->load(std::memory_order_relaxed)) {
            return false;
        }
    }
    return true;
}

bool ResourcePool::EnsureUploadBuffer() {
    if (upload_buffer_ && upload_mapped_) {
        return true;
    }

    auto* d3d = device_.Device();
    D3D12_RESOURCE_DESC tex_desc{};
    tex_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex_desc.Width = width_;
    tex_desc.Height = height_;
    tex_desc.DepthOrArraySize = 1;
    tex_desc.MipLevels = 1;
    tex_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    UINT num_rows = 0;
    UINT64 row_size = 0;
    d3d->GetCopyableFootprints(&tex_desc, 0, 1, 0, nullptr, &num_rows, &row_size, &upload_size_);
    upload_row_pitch_ = static_cast<uint32_t>(row_size);

    D3D12_HEAP_PROPERTIES upload_heap{};
    upload_heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC upload_desc{};
    upload_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upload_desc.Width = upload_size_;
    upload_desc.Height = 1;
    upload_desc.DepthOrArraySize = 1;
    upload_desc.MipLevels = 1;
    upload_desc.Format = DXGI_FORMAT_UNKNOWN;
    upload_desc.SampleDesc.Count = 1;
    upload_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    if (FAILED(d3d->CreateCommittedResource(
            &upload_heap, D3D12_HEAP_FLAG_NONE, &upload_desc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload_buffer_)))) {
        return false;
    }

    if (FAILED(upload_buffer_->Map(0, nullptr, &upload_mapped_))) {
        upload_buffer_.Reset();
        upload_mapped_ = nullptr;
        return false;
    }
    return true;
}

void ResourcePool::ScaleCpuBGRAToUpload(
    const uint8_t* src,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t src_pitch,
    uint8_t alpha,
    const std::atomic<bool>* cancel) {
    auto* dst_bytes = static_cast<uint8_t*>(upload_mapped_);
    const uint32_t alpha32 = static_cast<uint32_t>(alpha) << 24;
    const __m256i alpha_mask = _mm256_set1_epi32(static_cast<int32_t>(0x00FFFFFFu));
    const __m256i alpha_or = _mm256_set1_epi32(static_cast<int32_t>(alpha32));

    const bool exact_half =
        src_width == width_ * 2 && src_height == height_ * 2;

    for (uint32_t dy = 0; dy < height_; ++dy) {
        const uint32_t sy = exact_half ? dy * 2 : (dy * src_height) / height_;
        const uint8_t* src_row = src + static_cast<size_t>(sy) * src_pitch;
        uint8_t* dst_row = dst_bytes + static_cast<size_t>(dy) * upload_row_pitch_;

        uint32_t dx = 0;
        if (exact_half) {
            for (; dx + 8 <= width_; dx += 8) {
                alignas(32) uint32_t gathered[8]{};
                for (uint32_t i = 0; i < 8; ++i) {
                    gathered[i] = *reinterpret_cast<const uint32_t*>(
                        src_row + static_cast<size_t>((dx + i) * 2) * 4);
                }
                __m256i pix = _mm256_load_si256(reinterpret_cast<const __m256i*>(gathered));
                pix = _mm256_and_si256(pix, alpha_mask);
                pix = _mm256_or_si256(pix, alpha_or);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst_row + dx * 4), pix);
            }
        }

        for (; dx < width_; ++dx) {
            const uint32_t sx = exact_half ? dx * 2 : (dx * src_width) / width_;
            uint32_t pixel = *reinterpret_cast<const uint32_t*>(
                src_row + static_cast<size_t>(sx) * 4);
            pixel = (pixel & 0x00FFFFFFu) | alpha32;
            *reinterpret_cast<uint32_t*>(dst_row + dx * 4) = pixel;
        }

        if (cancel && (dy & 63u) == 0 && !cancel->load(std::memory_order_relaxed)) {
            return;
        }
    }
}

bool ResourcePool::UploadCpuBGRAToPresent(
    const uint8_t* src,
    uint32_t src_width,
    uint32_t src_height,
    uint32_t src_pitch,
    uint32_t slot,
    float opacity,
    const std::atomic<bool>* cancel) {
    if (!src || slot >= FRAME_LATENCY || !present_textures_[slot] || src_width == 0 || src_height == 0) {
        return false;
    }
    if (!EnsureUploadBuffer() || !EnsureDirectCopyContext()) {
        return false;
    }

    const uint64_t prior_fence = slot_present_fence_[slot];
    if (prior_fence != 0 && !WaitForGpu(prior_fence, cancel)) {
        return false;
    }

    const uint8_t alpha = static_cast<uint8_t>((std::clamp)(opacity, 0.0f, 1.0f) * 255.0f);
    ScaleCpuBGRAToUpload(src, src_width, src_height, src_pitch, alpha, cancel);
    if (cancel && !cancel->load(std::memory_order_relaxed)) {
        return false;
    }

    direct_alloc_->Reset();
    direct_list_->Reset(direct_alloc_.Get(), nullptr);
    Transition(
        direct_list_.Get(),
        present_textures_[slot].Get(),
        D3D12_RESOURCE_STATE_COMMON,
        D3D12_RESOURCE_STATE_COPY_DEST);

    D3D12_TEXTURE_COPY_LOCATION dst_loc{
        .pResource = present_textures_[slot].Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
        .SubresourceIndex = 0};

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    footprint.Footprint.Width = width_;
    footprint.Footprint.Height = height_;
    footprint.Footprint.Depth = 1;
    footprint.Footprint.RowPitch = upload_row_pitch_;
    footprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;

    D3D12_TEXTURE_COPY_LOCATION src_loc{
        .pResource = upload_buffer_.Get(),
        .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,
        .PlacedFootprint = footprint};

    direct_list_->CopyTextureRegion(&dst_loc, 0, 0, 0, &src_loc, nullptr);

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
    slot_present_fence_[slot] = direct_fence_value_;
    return true;
}

bool ResourcePool::WaitForSlotPresentReady(uint32_t slot, const std::atomic<bool>* cancel) {
    if (slot >= FRAME_LATENCY) {
        return false;
    }
    const uint64_t fence = slot_present_fence_[slot];
    if (fence == 0) {
        return true;
    }
    return WaitForGpu(fence, cancel);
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
    return WaitForGpu(direct_fence_value_, nullptr);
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
    return WaitForGpu(direct_fence_value_, nullptr);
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