#pragma once

#include <Windows.h>
#include <shellapi.h>
#include <functional>
#include <string>

namespace vro {

class SystemTray {
public:
    using MenuCallback = std::function<void(UINT command)>;

    bool Initialize(HINSTANCE instance, const std::wstring& tooltip);
    void Shutdown();

    void SetMenuCallback(MenuCallback cb) { menu_callback_ = std::move(cb); }
    bool ProcessMessages();

    static constexpr UINT WM_TRAYICON = WM_USER + 1;
    static constexpr UINT CMD_EXIT = 1001;
    static constexpr UINT CMD_TOGGLE_HUD = 1002;
    static constexpr UINT CMD_OPACITY_UP = 1003;
    static constexpr UINT CMD_OPACITY_DOWN = 1004;
    static constexpr UINT CMD_TOGGLE_DESKTOP = 1005;
    static constexpr UINT CMD_CYCLE_ATTACH = 1006;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    void ShowContextMenu();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    NOTIFYICONDATAW nid_{};
    MenuCallback menu_callback_;
};

}  // namespace vro