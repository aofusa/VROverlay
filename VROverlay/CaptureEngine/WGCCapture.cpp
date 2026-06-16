#include "CaptureEngine/WGCCapture.h"
#include "include/ConsoleLog.h"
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
    FinishFrame();
    bridge_.Shutdown();
    frame_ring_.clear();
}

bool WGCCapture::BeginFrame(const std::atomic<bool>* cancel) {
    return bridge_.BeginD3D12Access(cancel);
}

void WGCCapture::FinishFrame() {
    bridge_.EndD3D12Access();
}

void WGCCapture::DiscardPendingFrame(const std::atomic<bool>* cancel) {
    bridge_.DiscardPendingFrame(cancel);
}

bool WGCCapture::CopyToLocalScratch(D3D12Device& device, const std::atomic<bool>* cancel) {
    return bridge_.CopySharedToLocal(device, cancel);
}

ID3D12Resource* WGCCapture::LocalScratch() const noexcept {
    return bridge_.LocalScratch();
}

void WGCCapture::CaptureThreadProc(std::wstring window_title) {
    PinThreadToPCores();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    init_apartment(apartment_type::multi_threaded);

    const HWND hwnd = FindWindowByTitle(window_title);
    if (!hwnd) {
        log::WarnW(L"WGC capture: window not found (%s)", window_title.c_str());
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3d11_ctx;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(
            device_.Adapter(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 2, D3D11_SDK_VERSION, &d3d11_device, nullptr, &d3d11_ctx))) {
        log::Error("WGC capture: D3D11CreateDevice failed");
        running_ = false;
        return;
    }

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device;
    if (FAILED(d3d11_device.As(&dxgi_device))) {
        log::Error("WGC capture: IDXGIDevice unavailable");
        running_ = false;
        return;
    }

    winrt::com_ptr<::IInspectable> d3d_inspectable;
    if (FAILED(CreateDirect3D11DeviceFromDXGIDevice(dxgi_device.Get(), d3d_inspectable.put()))) {
        log::Error("WGC capture: CreateDirect3D11DeviceFromDXGIDevice failed");
        running_ = false;
        return;
    }
    IDirect3DDevice winrt_device = d3d_inspectable.as<IDirect3DDevice>();

    auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    interop->CreateForWindow(hwnd, guid_of<GraphicsCaptureItem>(), put_abi(item));
    if (!item) {
        log::ErrorW(L"WGC capture: GraphicsCaptureItem creation failed (%s)", window_title.c_str());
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
    log::InfoW(L"WGC capture: started for window %s (%dx%d)", window_title.c_str(), size.Width, size.Height);

    if (!bridge_.EnsureSize(
            device_, d3d11_device.Get(), d3d11_ctx.Get(),
            static_cast<uint32_t>(size.Width), static_cast<uint32_t>(size.Height))) {
        log::Error("WGC capture: shared bridge initialization failed");
        running_ = false;
        session.Close();
        pool.Close();
        return;
    }

    uint64_t frames_copied = 0;
    uint64_t frames_failed = 0;

    while (running_.load(std::memory_order_relaxed)) {
        const auto frame = pool.TryGetNextFrame();
        if (!frame) {
            Sleep(0);
            continue;
        }

        const auto surface = frame.Surface();
        winrt::com_ptr<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
        surface.as(access);
        Microsoft::WRL::ComPtr<ID3D11Texture2D> d3d11_tex;
        if (FAILED(access->GetInterface(IID_PPV_ARGS(&d3d11_tex)))) {
            continue;
        }

        if (bridge_.CopyFrom(d3d11_tex.Get(), &running_)) {
            CapturedFrame cf{
                .texture = bridge_.D3D12Texture(),
                .present_time = 0,
                .width = static_cast<uint32_t>(size.Width),
                .height = static_cast<uint32_t>(size.Height)};
            if (!frame_ring_.push(std::move(cf))) {
                CapturedFrame discard{};
                static_cast<void>(frame_ring_.pop(discard));
                static_cast<void>(frame_ring_.push(std::move(cf)));
            }
            ++frames_copied;
            if (frames_copied == 1) {
                log::InfoW(L"WGC capture: first frame bridged to D3D12 (%s)", window_title.c_str());
            }
        } else {
            ++frames_failed;
            if (frames_failed == 1) {
                log::WarnW(L"WGC capture: D3D11->D3D12 bridge copy failed (%s)", window_title.c_str());
            }
        }
    }

    if (frames_copied == 0) {
        log::WarnW(L"WGC capture: thread exiting with zero successful frames (%s)", window_title.c_str());
    }

    session.Close();
    pool.Close();
}

}  // namespace vro