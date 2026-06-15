#include "GPU/WristHUDRenderer.h"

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
    D3D12_HEAP_PROPERTIES upload_heap{};
    upload_heap.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC upload_desc{};
    upload_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upload_desc.Width = width * height * 4;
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
    D3D12_RESOURCE_DESC tex_desc{};
    tex_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex_desc.Width = width;
    tex_desc.Height = height;
    tex_desc.DepthOrArraySize = 1;
    tex_desc.MipLevels = 1;
    tex_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    tex_desc.SampleDesc.Count = 1;
    tex_desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    return SUCCEEDED(d3d->CreateCommittedResource(
        &default_heap, D3D12_HEAP_FLAG_NONE, &tex_desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&hud_texture_)));
}

void WristHUDRenderer::Shutdown() {
    if (upload_mapped_) {
        upload_buffer_->Unmap(0, nullptr);
        upload_mapped_ = nullptr;
    }
    font_atlas_.Reset();
    upload_buffer_.Reset();
    hud_texture_.Reset();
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
    wchar_t ch, uint32_t x, uint32_t y, uint32_t* pixels, uint32_t stride) {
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
    } else {
        static const uint8_t dash[] = {0x08, 0x08, 0x08, 0x08, 0, 0, 0};
        pattern = dash;
    }

    for (uint32_t row = 0; row < 7; ++row) {
        for (uint32_t col = 0; col < 8; ++col) {
            if (pattern[row] & (1u << (7 - col))) {
                const uint32_t px = x + col;
                const uint32_t py = y + row + 1;
                if (px < stride && py < 64) {
                    pixels[py * stride + px] = 0xFFFFFFFF;
                }
            }
        }
    }
}

bool WristHUDRenderer::UpdateTexture(
    const std::vector<HudTextLine>& lines,
    Microsoft::WRL::ComPtr<ID3D12Resource>& out_texture) {
    if (!upload_mapped_) {
        return false;
    }

    auto* dst = static_cast<uint32_t*>(upload_mapped_);
    std::fill(dst, dst + width_ * height_, 0xC0202030);

    uint32_t y = 8;
    for (const auto& line : lines) {
        uint32_t x = 8;
        for (wchar_t ch : line.text) {
            DrawGlyph(ch, x, y, dst, width_);
            x += 8;
        }
        y += static_cast<uint32_t>(16 + line.y_offset);
    }

    out_texture = hud_texture_;
    return true;
}

}  // namespace vro