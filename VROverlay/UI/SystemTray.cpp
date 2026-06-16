#include "UI/SystemTray.h"
#include "include/ConsoleLog.h"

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
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        log::Error("RegisterClassW failed (GetLastError=%lu)", GetLastError());
        return false;
    }

    hwnd_ = CreateWindowW(
        L"VROverlayTrayClass", L"VROverlay", 0, 0, 0, 0, 0, nullptr, nullptr, instance_, nullptr);
    if (!hwnd_) {
        log::Error("CreateWindowW failed (GetLastError=%lu)", GetLastError());
        return false;
    }

    nid_.cbSize = sizeof(NOTIFYICONDATAW);
    nid_.hWnd = hwnd_;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    nid_.uCallbackMessage = WM_TRAYICON;
    nid_.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid_.szTip, tooltip.c_str(), _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_ADD, &nid_)) {
        log::Error("Shell_NotifyIconW(NIM_ADD) failed (GetLastError=%lu)", GetLastError());
        return false;
    }

    nid_.uVersion = NOTIFYICON_VERSION_4;
    if (!Shell_NotifyIconW(NIM_SETVERSION, &nid_)) {
        log::Warn("Shell_NotifyIconW(NIM_SETVERSION) failed (GetLastError=%lu)", GetLastError());
    }
    log::Info("System tray icon registered");
    return true;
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
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

LRESULT CALLBACK SystemTray::WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (!g_tray) {
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    if (msg == WM_TRAYICON) {
        const UINT event = LOWORD(lparam);
        if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
            g_tray->ShowContextMenu();
        }
        return 0;
    }
    if (msg == WM_COMMAND && g_tray->menu_callback_) {
        const UINT cmd = LOWORD(wparam);
        g_tray->menu_callback_(cmd);
        if (cmd == CMD_EXIT) {
            DestroyWindow(hwnd);
        }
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
    if (!menu) {
        return;
    }
    AppendMenuW(menu, MF_STRING, CMD_TOGGLE_HUD, L"Toggle Wrist HUD");
    AppendMenuW(menu, MF_STRING, CMD_TOGGLE_DESKTOP, L"Toggle Desktop Overlay");
    AppendMenuW(menu, MF_STRING, CMD_CYCLE_ATTACH, L"Cycle Attach Mode");
    AppendMenuW(menu, MF_STRING, CMD_OPACITY_UP, L"Opacity +0.05");
    AppendMenuW(menu, MF_STRING, CMD_OPACITY_DOWN, L"Opacity -0.05");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    const UINT flags = TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD;
    const UINT cmd = TrackPopupMenuEx(menu, flags, pt.x, pt.y, hwnd_, nullptr);
    DestroyMenu(menu);

    if (cmd != 0) {
        SendMessageW(hwnd_, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
    }
    PostMessageW(hwnd_, WM_NULL, 0, 0);
}

}  // namespace vro