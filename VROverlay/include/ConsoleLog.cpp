#include "ConsoleLog.h"

#include <Windows.h>

#include <cstdarg>
#include <io.h>
#include <fcntl.h>

namespace vro::log {
namespace {

FILE* g_stdout = nullptr;
FILE* g_stderr = nullptr;
bool g_attached = false;

void WriteLine(FILE* stream, const char* level, const char* message) noexcept {
    if (!stream) {
        return;
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(
        stream,
        "[%04u-%02u-%02u %02u:%02u:%02u] [%s] %s\n",
        st.wYear,
        st.wMonth,
        st.wDay,
        st.wHour,
        st.wMinute,
        st.wSecond,
        level,
        message);
    std::fflush(stream);
}

void VPrint(FILE* stream, const char* level, const char* fmt, std::va_list args) noexcept {
    char buffer[2048]{};
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    WriteLine(stream, level, buffer);
}

void VPrintW(FILE* stream, const char* level, const wchar_t* fmt, std::va_list args) noexcept {
    wchar_t wbuffer[2048]{};
    _vsnwprintf_s(wbuffer, _TRUNCATE, fmt, args);
    char buffer[4096]{};
    WideCharToMultiByte(CP_UTF8, 0, wbuffer, -1, buffer, sizeof(buffer), nullptr, nullptr);
    WriteLine(stream, level, buffer);
}

}  // namespace

void Init() noexcept {
    if (g_stdout) {
        return;
    }

    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        g_attached = true;
    } else {
        AllocConsole();
        g_attached = false;
    }

    freopen_s(&g_stdout, "CONOUT$", "w", stdout);
    freopen_s(&g_stderr, "CONOUT$", "w", stderr);
    SetConsoleOutputCP(CP_UTF8);

    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode)) {
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }

    Info("VROverlay console logging enabled");
}

void Shutdown() noexcept {
    if (!g_attached && GetConsoleWindow() != nullptr) {
        FreeConsole();
    }
    g_stdout = nullptr;
    g_stderr = nullptr;
}

void Info(const char* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrint(stdout, "INFO", fmt, args);
    va_end(args);
}

void Warn(const char* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrint(stdout, "WARN", fmt, args);
    va_end(args);
}

void Error(const char* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrint(stderr, "ERROR", fmt, args);
    va_end(args);
}

void InfoW(const wchar_t* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrintW(stdout, "INFO", fmt, args);
    va_end(args);
}

void WarnW(const wchar_t* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrintW(stdout, "WARN", fmt, args);
    va_end(args);
}

void ErrorW(const wchar_t* fmt, ...) noexcept {
    std::va_list args;
    va_start(args, fmt);
    VPrintW(stderr, "ERROR", fmt, args);
    va_end(args);
}

}  // namespace vro::log