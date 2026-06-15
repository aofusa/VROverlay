#include "UI/SystemTray.h"

namespace vro {

namespace {
SystemTray* g_tray = nullptr;
}

bool SystemTray::Initialize(HINSTANCE instance, const std::wstring& tooltip) {
    instance_ = instance;
    g_tray = this;

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance_;
    wc.lpszClassName = L"VROverlayTrayClass";
    RegisterClassW(&wc);

    hwnd_ = CreateWindowW(L"VROverlayTrayClass", L"VROverlay", 0, 0, 0, 0, 0, nullptr, nullptr, instance_, nullptr);
    if (!hwnd_) {
        return false;
    }

    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = hwnd_;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAYICON;
    nid_.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid_.szTip, tooltip.c_str(), _TRUNCATE);
    return Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
}

void SystemTray::Shutdown() {
    if (nid_.hWnd) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        nid_.hWnd = nullptr;
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    g_tray = nullptr;
}

bool SystemTray::ProcessMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, hwnd_, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return msg.message != WM_QUIT;
}

LRESULT CALLBACK SystemTray::WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (!g_tray) {
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    if (msg == WM_TRAYICON) {
        if (lparam == WM_RBUTTONUP) {
            g_tray->ShowContextMenu();
        }
        return 0;
    }
    if (msg == WM_COMMAND && g_tray->menu_callback_) {
        g_tray->menu_callback_(LOWORD(wparam));
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void SystemTray::ShowContextMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, CMD_TOGGLE_HUD, L"Toggle Wrist HUD");
    AppendMenuW(menu, MF_STRING, CMD_OPACITY_UP, L"Opacity +0.05");
    AppendMenuW(menu, MF_STRING, CMD_OPACITY_DOWN, L"Opacity -0.05");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
}

}  // namespace vro