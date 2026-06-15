#pragma once

#include "GPU/D3D12Device.h"

#include <d3d12.h>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace vro {

struct HudTextLine {
    std::wstring text;
    float y_offset = 0.0f;
};

class WristHUDRenderer {
public:
    explicit WristHUDRenderer(D3D12Device& device);

    bool Initialize(uint32_t width, uint32_t height);
    void Shutdown();

    bool UpdateTexture(
        const std::vector<HudTextLine>& lines,
        Microsoft::WRL::ComPtr<ID3D12Resource>& out_texture);

    [[nodiscard]] ID3D12Resource* FontAtlas() const noexcept { return font_atlas_.Get(); }

private:
    bool CreateFontAtlas();
    void DrawGlyph(wchar_t ch, uint32_t x, uint32_t y, uint32_t* pixels, uint32_t stride);

    D3D12Device& device_;
    uint32_t width_ = 512;
    uint32_t height_ = 256;
    Microsoft::WRL::ComPtr<ID3D12Resource> hud_texture_;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer_;
    Microsoft::WRL::ComPtr<ID3D12Resource> font_atlas_;
    void* upload_mapped_ = nullptr;
};

}  // namespace vro