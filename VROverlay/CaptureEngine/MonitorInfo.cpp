#include "CaptureEngine/MonitorInfo.h"
#include "Config/ConfigManager.h"

#include <algorithm>
#include <dxgi1_2.h>
#include <wrl/client.h>

namespace vro {

bool QueryMonitorSize(
    uint32_t monitor_index,
    uint32_t& out_width,
    uint32_t& out_height) noexcept {
    out_width = 0;
    out_height = 0;

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(factory->EnumAdapters1(0, &adapter))) {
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

uint32_t ChoosePoolWidth(const OverlayConfig* overlays, size_t count) noexcept {
    uint32_t width = 1920;
    for (size_t i = 0; i < count; ++i) {
        if (overlays[i].capture_mode != CaptureMode::DXGI) {
            continue;
        }
        uint32_t monitor_width = 0;
        uint32_t monitor_height = 0;
        if (QueryMonitorSize(overlays[i].monitor_index, monitor_width, monitor_height)) {
            width = (std::max)(width, monitor_width);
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
        uint32_t monitor_width = 0;
        uint32_t monitor_height = 0;
        if (QueryMonitorSize(overlays[i].monitor_index, monitor_width, monitor_height)) {
            height = (std::max)(height, monitor_height);
        }
    }
    return height;
}

}  // namespace vro