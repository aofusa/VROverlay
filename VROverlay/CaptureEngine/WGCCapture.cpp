#include "CaptureEngine/WGCCapture.h"
#include "include/ThreadAffinity.h"

#include <d3d11.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#pragma comment(lib, "dwmapi.lib")

using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;

namespace vro {

WGCCapture::WGCCapture(D3D12Device& device) : device_(device) {}

WGCCapture::~WGCCapture() {
    Stop();
}

HWND WGCCapture::FindWindowByTitle(const std::wstring& title) {
    struct EnumData {
        std::wstring target;
        HWND result = nullptr;
    } data{title, nullptr};

    EnumWindows(
        [](HWND hwnd, LPARAM lparam) -> BOOL {
            auto* d = reinterpret_cast<EnumData*>(lparam);
            if (!IsWindowVisible(hwnd)) {
                return TRUE;
            }
            wchar_t buf[512]{};
            GetWindowTextW(hwnd, buf, 512);
            if (d->target == buf) {
                d->result = hwnd;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&data));
    return data.result;
}

bool WGCCapture::Start(const std::wstring& window_title) {
    if (running_.exchange(true)) {
        return true;
    }
    thread_ = std::thread(&WGCCapture::CaptureThreadProc, this, window_title);
    return true;
}

void WGCCapture::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    frame_ring_.clear();
}

void WGCCapture::CaptureThreadProc(std::wstring window_title) {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    init_apartment(apartment_type::multi_threaded);

    const HWND hwnd = FindWindowByTitle(window_title);
    if (!hwnd) {
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 2, D3D11_SDK_VERSION, &d3d11_device, nullptr, &d3d11_ctx))) {
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device;
    if (FAILED(d3d11_device.As(&dxgi_device))) {
        running_ = false;
        return;
    }

    winrt::com_ptr<::IInspectable> d3d_inspectable;
    if (FAILED(CreateDirect3D11DeviceFromDXGIDevice(dxgi_device.Get(), d3d_inspectable.put()))) {
        running_ = false;
        return;
    }
    IDirect3DDevice winrt_device = d3d_inspectable.as<IDirect3DDevice>();

    auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    interop->CreateForWindow(hwnd, guid_of<GraphicsCaptureItem>(), put_abi(item));
    if (!item) {
        running_ = false;
        return;
    }

    const auto size = item.Size();
    Direct3D11CaptureFramePool pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
        winrt_device,
        DirectXPixelFormat::B8G8R8A8UIntNormalized,
        2,
        size);

    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();

    while (running_.load(std::memory_order_relaxed)) {
        const auto frame = pool.TryGetNextFrame();
        if (!frame) {
            Sleep(1);
            continue;
        }

        const auto surface = frame.Surface();
        winrt::com_ptr<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
        surface.as(access);
        Microsoft::WRL::ComPtr<ID3D11Texture2D> d3d11_tex;
        if (FAILED(access->GetInterface(IID_PPV_ARGS(&d3d11_tex)))) {
            continue;
        }

        Microsoft::WRL::ComPtr<IDXGIResource> dxgi_res;
        if (FAILED(d3d11_tex.As(&dxgi_res))) {
            continue;
        }

        Microsoft::WRL::ComPtr<ID3D12Resource> tex;
        if (device_.OpenSharedResourceFromDxgi(dxgi_res.Get(), tex)) {
            CapturedFrame cf{
                .texture = tex,
                .present_time = 0,
                .width = static_cast<uint32_t>(size.Width),
                .height = static_cast<uint32_t>(size.Height)};
            if (!frame_ring_.push(std::move(cf))) {
                CapturedFrame discard{};
                static_cast<void>(frame_ring_.pop(discard));
                static_cast<void>(frame_ring_.push(std::move(cf)));
            }
        }
    }

    session.Close();
    pool.Close();
}

}  // namespace vro