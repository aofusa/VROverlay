#pragma once

#include "GPU/D3D12Device.h"
#include "UI/WristHudLayout.h"

#include <d3d12.h>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace vro {

class WristHUDRenderer {
public:
    explicit WristHUDRenderer(D3D12Device& device);

    bool Initialize(uint32_t width, uint32_t height);
    void Shutdown();

    bool UpdateTexture(
        const WristHudModel& model,
        const HudPointerVisual& pointer,
        Microsoft::WRL::ComPtr<ID3D12Resource>& out_texture);

    [[nodiscard]] ID3D12Resource* FontAtlas() const noexcept { return font_atlas_.Get(); }

private:
    bool CreateFontAtlas();
    bool CreateCopyContext();
    bool UploadPixelsToGpu();
    void DrawGlyph(
        wchar_t ch,
        uint32_t x,
        uint32_t y,
        uint32_t* pixels,
        uint32_t stride,
        uint32_t scale = 1) const noexcept;
    void DrawFilledRect(
        uint32_t* pixels,
        uint32_t x0,
        uint32_t y0,
        uint32_t x1,
        uint32_t y1,
        uint32_t color) const noexcept;
    void DrawPointerOverlay(
        uint32_t* pixels,
        const WristHudModel& model,
        const HudPointerVisual& pointer) const noexcept;

    D3D12Device& device_;
    uint32_t width_ = 512;
    uint32_t height_ = 256;
    uint32_t row_pitch_ = 0;
    uint64_t upload_size_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> hud_texture_;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer_;
    Microsoft::WRL::ComPtr<ID3D12Resource> font_atlas_;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> copy_alloc_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> copy_list_;
    Microsoft::WRL::ComPtr<ID3D12Fence> copy_fence_;
    HANDLE copy_event_ = nullptr;
    uint64_t copy_fence_value_ = 0;
    void* upload_mapped_ = nullptr;
    bool texture_ready_ = false;
};

}  // namespace vro