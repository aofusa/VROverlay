#include "CaptureEngine/MonitorInfo.h"
#include "Config/ConfigManager.h"

#include <algorithm>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

namespace vro {
namespace {

Microsoft::WRL::ComPtr<IDXGIAdapter1> FindPrimaryAdapter() noexcept {
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return nullptr;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(factory->EnumAdapters1(0, &adapter))) {
        return nullptr;
    }
    return adapter;
}

bool QueryDuplicationSizeOnAdapter(
    IDXGIAdapter1* adapter,
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept {
    out_width = 0;
    out_height = 0;
    if (!adapter) {
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    Microsoft::WRL::ComPtr<IDXGIOutput1> output1;
    if (FAILED(adapter->EnumOutputs(monitor_index, &output)) || FAILED(output.As(&output1))) {
        return false;
    }

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(
            adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
            &device, nullptr, &ctx))) {
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> dup;
    if (FAILED(output1->DuplicateOutput(device.Get(), &dup))) {
        return false;
    }

    DXGI_OUTDUPL_DESC dup_desc{};
    dup->GetDesc(&dup_desc);
    out_width = dup_desc.ModeDesc.Width;
    out_height = dup_desc.ModeDesc.Height;
    return out_width > 0 && out_height > 0;
}

}  // namespace

bool QueryMonitorSize(
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept {
    out_width = 0;
    out_height = 0;

    const auto adapter = FindPrimaryAdapter();
    if (!adapter) {
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    if (FAILED(adapter->EnumOutputs(monitor_index, &output))) {
        return false;
    }

    DXGI_OUTPUT_DESC desc{};
    if (FAILED(output->GetDesc(&desc))) {
        return false;
    }

    out_width = desc.DesktopCoordinates.right - desc.DesktopCoordinates.left;
    out_height = desc.DesktopCoordinates.bottom - desc.DesktopCoordinates.top;
    return out_width > 0 && out_height > 0;
}

bool QueryMonitorDesktopRect(
    uint32_t monitor_index,
    MonitorDesktopRect& out_rect) noexcept {
    out_rect = {};
    uint32_t width = 0;
    uint32_t height = 0;
    if (!QueryMonitorSize(monitor_index, width, height)) {
        return false;
    }

    const auto adapter = FindPrimaryAdapter();
    if (!adapter) {
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    if (FAILED(adapter->EnumOutputs(monitor_index, &output))) {
        return false;
    }

    DXGI_OUTPUT_DESC desc{};
    if (FAILED(output->GetDesc(&desc))) {
        return false;
    }

    out_rect.left = desc.DesktopCoordinates.left;
    out_rect.top = desc.DesktopCoordinates.top;
    out_rect.width = static_cast<int32_t>(width);
    out_rect.height = static_cast<int32_t>(height);
    return out_rect.width > 0 && out_rect.height > 0;
}

bool QueryDuplicationSize(
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept {
    const auto adapter = FindPrimaryAdapter();
    return QueryDuplicationSizeOnAdapter(adapter.Get(), monitor_index, out_width, out_height);
}

uint32_t ChoosePoolWidth(const OverlayConfig* overlays, size_t count) noexcept {
    uint32_t width = 1920;
    for (size_t i = 0; i < count; ++i) {
        if (overlays[i].capture_mode != CaptureMode::DXGI) {
            continue;
        }
        uint32_t desktop_width = 0;
        uint32_t desktop_height = 0;
        uint32_t dup_width = 0;
        uint32_t dup_height = 0;
        if (QueryMonitorSize(overlays[i].monitor_index, desktop_width, desktop_height)) {
            width = (std::max)(width, desktop_width);
        }
        if (QueryDuplicationSize(overlays[i].monitor_index, dup_width, dup_height)) {
            width = (std::max)(width, dup_width);
        }
    }
    return width;
}

uint32_t ChoosePoolHeight(const OverlayConfig* overlays, size_t count) noexcept {
    uint32_t height = 1080;
    for (size_t i = 0; i < count; ++i) {
        if (overlays[i].capture_mode != CaptureMode::DXGI) {
            continue;
        }
        uint32_t desktop_width = 0;
        uint32_t desktop_height = 0;
        uint32_t dup_width = 0;
        uint32_t dup_height = 0;
        if (QueryMonitorSize(overlays[i].monitor_index, desktop_width, desktop_height)) {
            height = (std::max)(height, desktop_height);
        }
        if (QueryDuplicationSize(overlays[i].monitor_index, dup_width, dup_height)) {
            height = (std::max)(height, dup_height);
        }
    }
    return height;
}

}  // namespace vro