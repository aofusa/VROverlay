#include "GPU/WristHUDRenderer.h"
#include "GPU/WristHudFont.h"

#include <algorithm>
#include <cwchar>
#include <cstring>

namespace vro {

WristHUDRenderer::WristHUDRenderer(D3D12Device& device) : device_(device) {}

bool WristHUDRenderer::Initialize(uint32_t width, uint32_t height) {
    width_ = width;
    height_ = height;
    if (!CreateFontAtlas()) {
        return false;
    }

    auto* d3d = device_.Device();

    D3D12_RESOURCE_DESC tex_desc{};
    tex_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex_desc.Width = width;
    tex_desc.Height = height;
    tex_desc.DepthOrArraySize = 1;
    tex_desc.MipLevels = 1;
    tex_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    UINT64 row_size = 0;
    UINT num_rows = 0;
    d3d->GetCopyableFootprints(
        &tex_desc, 0, 1, 0, nullptr, &num_rows, &row_size, &upload_size_);
    row_pitch_ = static_cast<uint32_t>(row_size);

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

    D3D12_RANGE read_range{};
    upload_buffer_->Map(0, &read_range, &upload_mapped_);

    D3D12_HEAP_PROPERTIES default_heap{};
    default_heap.Type = D3D12_HEAP_TYPE_DEFAULT;

    if (FAILED(d3d->CreateCommittedResource(
            &default_heap, D3D12_HEAP_FLAG_NONE, &tex_desc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&hud_texture_)))) {
        return false;
    }

    return CreateCopyContext();
}

bool WristHUDRenderer::CreateCopyContext() {
    auto* d3d = device_.Device();
    if (FAILED(d3d->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&copy_alloc_)))) {
        return false;
    }
    if (FAILED(d3d->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT, copy_alloc_.Get(), nullptr,
            IID_PPV_ARGS(&copy_list_)))) {
        return false;
    }
    copy_list_->Close();
    if (FAILED(d3d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&copy_fence_)))) {
        return false;
    }
    copy_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return copy_event_ != nullptr;
}

void WristHUDRenderer::Shutdown() {
    if (copy_event_) {
        CloseHandle(copy_event_);
        copy_event_ = nullptr;
    }
    copy_fence_.Reset();
    copy_list_.Reset();
    copy_alloc_.Reset();
    if (upload_mapped_) {
        upload_buffer_->Unmap(0, nullptr);
        upload_mapped_ = nullptr;
    }
    font_atlas_.Reset();
    upload_buffer_.Reset();
    hud_texture_.Reset();
    texture_ready_ = false;
}

bool WristHUDRenderer::CreateFontAtlas() {
    constexpr uint32_t atlas_w = 128;
    constexpr uint32_t atlas_h = 64;
    std::vector<uint32_t> pixels(atlas_w * atlas_h, 0xFF202030);

    for (wchar_t ch = L'0'; ch <= L'9'; ++ch) {
        DrawGlyph(ch, static_cast<uint32_t>((ch - L'0') * 8), 0, pixels.data(), atlas_w);
    }
    DrawGlyph(L':', 80, 0, pixels.data(), atlas_w);
    DrawGlyph(L'%', 88, 0, pixels.data(), atlas_w);
    DrawGlyph(L'-', 96, 0, pixels.data(), atlas_w);

    auto* d3d = device_.Device();
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = atlas_w;
    desc.Height = atlas_h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    return SUCCEEDED(d3d->CreateCommittedResource(
        &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON,
        nullptr, IID_PPV_ARGS(&font_atlas_)));
}

void WristHUDRenderer::DrawGlyph(
    wchar_t ch,
    uint32_t x,
    uint32_t y,
    uint32_t* pixels,
    uint32_t stride,
    uint32_t scale) const noexcept {
    const uint32_t glyph_scale = scale > 0 ? scale : 1;
    static const uint8_t digit_patterns[10][7] = {
        {0x3E, 0x51, 0x49, 0x45, 0x3E, 0, 0},
        {0x00, 0x42, 0x7F, 0x40, 0x00, 0, 0},
        {0x62, 0x51, 0x49, 0x49, 0x46, 0, 0},
        {0x22, 0x41, 0x49, 0x49, 0x36, 0, 0},
        {0x18, 0x14, 0x12, 0x7F, 0x10, 0, 0},
        {0x27, 0x45, 0x45, 0x45, 0x39, 0, 0},
        {0x3C, 0x4A, 0x49, 0x49, 0x30, 0, 0},
        {0x01, 0x71, 0x09, 0x05, 0x03, 0, 0},
        {0x36, 0x49, 0x49, 0x49, 0x36, 0, 0},
        {0x06, 0x49, 0x49, 0x29, 0x1E, 0, 0},
    };

    const uint8_t* pattern = nullptr;
    if (ch >= L'0' && ch <= L'9') {
        pattern = digit_patterns[ch - L'0'];
    } else if (ch == L':') {
        static const uint8_t colon[] = {0x00, 0x36, 0x36, 0x00, 0, 0, 0};
        pattern = colon;
    } else if (ch == L'%') {
        static const uint8_t pct[] = {0x23, 0x13, 0x08, 0x64, 0x62, 0, 0};
        pattern = pct;
    } else if (ch == L'+') {
        static const uint8_t plus[] = {0x08, 0x08, 0x3E, 0x08, 0x08, 0, 0};
        pattern = plus;
    } else if (ch == L'[' || ch == L']') {
        static const uint8_t bracket_l[] = {0x0C, 0x10, 0x10, 0x10, 0x10, 0x0C, 0};
        static const uint8_t bracket_r[] = {0x30, 0x08, 0x08, 0x08, 0x08, 0x30, 0};
        pattern = ch == L'[' ? bracket_l : bracket_r;
    } else if (const uint8_t* letter = wristfont::PatternForLetter(ch)) {
        pattern = letter;
    } else if (ch == L' ') {
        return;
    } else {
        static const uint8_t dash[] = {0x08, 0x08, 0x08, 0x08, 0, 0, 0};
        pattern = dash;
    }

    for (uint32_t row = 0; row < 7; ++row) {
        for (uint32_t col = 0; col < 8; ++col) {
            if (pattern[row] & (1u << (7 - col))) {
                const uint32_t px0 = x + col * glyph_scale;
                const uint32_t py0 = y + (row + 1) * glyph_scale;
                const uint32_t px1 = px0 + glyph_scale;
                const uint32_t py1 = py0 + glyph_scale;
                DrawFilledRect(pixels, px0, py0, px1, py1, 0xFFFFFFFF);
            }
        }
    }
}

bool WristHUDRenderer::UploadPixelsToGpu() {
    if (!upload_mapped_ || !copy_list_ || !hud_texture_) {
        return false;
    }

    copy_alloc_->Reset();
    copy_list_->Reset(copy_alloc_.Get(), nullptr);

    if (texture_ready_) {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = hud_texture_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        copy_list_->ResourceBarrier(1, &barrier);
    }

    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource = hud_texture_.Get();
    dst.SubresourceIndex = 0;

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    footprint.Footprint.Width = width_;
    footprint.Footprint.Height = height_;
    footprint.Footprint.Depth = 1;
    footprint.Footprint.RowPitch = row_pitch_;
    footprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;

    D3D12_TEXTURE_COPY_LOCATION src{};
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.pResource = upload_buffer_.Get();
    src.PlacedFootprint = footprint;

    copy_list_->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

    D3D12_RESOURCE_BARRIER done{};
    done.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    done.Transition.pResource = hud_texture_.Get();
    done.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    done.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
    done.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    copy_list_->ResourceBarrier(1, &done);

    copy_list_->Close();

    ID3D12CommandList* lists[] = {copy_list_.Get()};
    device_.DirectQueue()->ExecuteCommandLists(1, lists);

    ++copy_fence_value_;
    device_.DirectQueue()->Signal(copy_fence_.Get(), copy_fence_value_);
    if (copy_fence_->GetCompletedValue() < copy_fence_value_) {
        copy_fence_->SetEventOnCompletion(copy_fence_value_, copy_event_);
        WaitForSingleObject(copy_event_, INFINITE);
    }

    texture_ready_ = true;
    return true;
}

void WristHUDRenderer::DrawFilledRect(
    uint32_t* pixels,
    uint32_t x0,
    uint32_t y0,
    uint32_t x1,
    uint32_t y1,
    uint32_t color) const noexcept {
    if (!pixels) {
        return;
    }
    const auto clamp_u32 = [](uint32_t value, uint32_t max_value) -> uint32_t {
        return value > max_value ? max_value : value;
    };
    x0 = clamp_u32(x0, width_ - 1);
    x1 = clamp_u32(x1, width_);
    y0 = clamp_u32(y0, height_ - 1);
    y1 = clamp_u32(y1, height_);
    for (uint32_t y = y0; y < y1; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            const uint32_t dst = pixels[y * width_ + x];
            const uint32_t src_a = (color >> 24) & 0xFF;
            const uint32_t src_r = (color >> 16) & 0xFF;
            const uint32_t src_g = (color >> 8) & 0xFF;
            const uint32_t src_b = color & 0xFF;
            const uint32_t dst_a = (dst >> 24) & 0xFF;
            const uint32_t dst_r = (dst >> 16) & 0xFF;
            const uint32_t dst_g = (dst >> 8) & 0xFF;
            const uint32_t dst_b = dst & 0xFF;
            const uint32_t out_a = src_a + (dst_a * (255 - src_a)) / 255;
            const uint32_t out_r = (src_r * src_a + dst_r * dst_a * (255 - src_a) / 255) / (out_a ? out_a : 1);
            const uint32_t out_g = (src_g * src_a + dst_g * dst_a * (255 - src_a) / 255) / (out_a ? out_a : 1);
            const uint32_t out_b = (src_b * src_a + dst_b * dst_a * (255 - src_a) / 255) / (out_a ? out_a : 1);
            pixels[y * width_ + x] = (out_a << 24) | (out_r << 16) | (out_g << 8) | out_b;
        }
    }
}

void WristHUDRenderer::DrawPointerOverlay(
    uint32_t* pixels,
    const WristHudModel& model,
    const HudPointerVisual& pointer) const noexcept {
    if (!pixels || !pointer.pointer_valid) {
        return;
    }

    const auto uv_to_x = [this](float u) -> uint32_t {
        return static_cast<uint32_t>(std::clamp(u, 0.0f, 1.0f) * static_cast<float>(width_ - 1));
    };
    const auto uv_to_y = [this](float v) -> uint32_t {
        return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(height_ - 1));
    };

    const uint32_t px = uv_to_x(pointer.pointer_u);
    const uint32_t py = uv_to_y(pointer.pointer_v);

    DrawFilledRect(pixels, 0, py, width_, py + 1, 0x30FFFFFF);
    DrawFilledRect(pixels, px, 0, px + 1, height_, 0x30FFFFFF);

    const HudParameter highlight =
        pointer.active != HudParameter::None ? pointer.active : pointer.hover;
    if (highlight != HudParameter::None) {
        for (const auto& row : model.rows) {
            if (row.parameter != highlight) {
                continue;
            }
            const uint32_t x0 = uv_to_x(row.x0);
            const uint32_t x1 = uv_to_x(row.x1);
            const uint32_t y0 = uv_to_y(row.y0);
            const uint32_t y1 = uv_to_y(row.y1);
            DrawFilledRect(pixels, x0, y0, x1, y1, 0x6040A0FF);

            const uint32_t slider_x = uv_to_x(std::clamp(pointer.slider_u, row.x0, row.x1));
            DrawFilledRect(pixels, x0, y0, slider_x, y1, 0x8030FF60);

            const uint32_t mid_y = (y0 + y1) / 2;
            DrawFilledRect(pixels, x0, mid_y, slider_x, mid_y + 2, 0xC0FFFFFF);
            break;
        }
    }

    constexpr uint32_t kRingRadius = 10;
    for (int dy = -static_cast<int>(kRingRadius); dy <= static_cast<int>(kRingRadius); ++dy) {
        for (int dx = -static_cast<int>(kRingRadius); dx <= static_cast<int>(kRingRadius); ++dx) {
            const int dist_sq = dx * dx + dy * dy;
            if (dist_sq < static_cast<int>((kRingRadius - 2) * (kRingRadius - 2)) ||
                dist_sq > static_cast<int>(kRingRadius * kRingRadius)) {
                continue;
            }
            const int x = static_cast<int>(px) + dx;
            const int y = static_cast<int>(py) + dy;
            if (x < 0 || y < 0 || x >= static_cast<int>(width_) || y >= static_cast<int>(height_)) {
                continue;
            }
            pixels[static_cast<uint32_t>(y) * width_ + static_cast<uint32_t>(x)] = 0xFFFFCC00;
        }
    }

    DrawFilledRect(pixels, px - 3, py - 3, px + 4, py + 4, 0xFFFFFFFF);
    DrawFilledRect(pixels, px - 12, py, px + 13, py + 2, 0xF0FFFFFF);
    DrawFilledRect(pixels, px, py - 12, px + 2, py + 13, 0xF0FFFFFF);

    wchar_t label[24]{};
    const int u_pct = static_cast<int>(std::clamp(pointer.pointer_u, 0.0f, 1.0f) * 100.0f + 0.5f);
    const int v_pct = static_cast<int>(std::clamp(pointer.pointer_v, 0.0f, 1.0f) * 100.0f + 0.5f);
    std::swprintf(label, 24, L"PTR %02d %02d", u_pct, v_pct);
    uint32_t tx = 8;
    const uint32_t ty = height_ > 18 ? height_ - 18 : 0;
    const uint32_t pointer_scale = model.text_scale > 0 ? model.text_scale : 1;
    for (wchar_t ch : label) {
        DrawGlyph(ch, tx, ty, pixels, width_, pointer_scale);
        tx += 8 * pointer_scale;
    }
}

bool WristHUDRenderer::UpdateTexture(
    const WristHudModel& model,
    const HudPointerVisual& pointer,
    Microsoft::WRL::ComPtr<ID3D12Resource>& out_texture) {
    if (!upload_mapped_) {
        return false;
    }

    const uint32_t text_scale = model.text_scale > 0 ? model.text_scale : 1;
    const uint32_t glyph_advance = 8 * text_scale;
    const uint32_t line_advance = kHudTextLineAdvance * text_scale;

    std::vector<uint32_t> pixels(width_ * height_, 0xC0202030);
    uint32_t y = kHudTextOriginY;
    for (const auto& line : model.lines) {
        uint32_t x = 8;
        for (wchar_t ch : line.text) {
            DrawGlyph(ch, x, y, pixels.data(), width_, text_scale);
            x += glyph_advance;
        }
        y += line_advance + static_cast<uint32_t>(line.y_offset);
    }

    DrawPointerOverlay(pixels.data(), model, pointer);

    auto* dst_bytes = static_cast<uint8_t*>(upload_mapped_);
    for (uint32_t row = 0; row < height_; ++row) {
        std::memcpy(
            dst_bytes + static_cast<size_t>(row) * row_pitch_,
            pixels.data() + static_cast<size_t>(row) * width_,
            static_cast<size_t>(width_) * sizeof(uint32_t));
    }

    if (!UploadPixelsToGpu()) {
        return false;
    }

    out_texture = hud_texture_;
    return true;
}

}  // namespace vro