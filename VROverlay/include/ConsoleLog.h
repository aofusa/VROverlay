#pragma once

#include <cstdio>

namespace vro::log {

void Init() noexcept;
void Shutdown() noexcept;

void Info(const char* fmt, ...) noexcept;
void Warn(const char* fmt, ...) noexcept;
void Error(const char* fmt, ...) noexcept;

void InfoW(const wchar_t* fmt, ...) noexcept;
void WarnW(const wchar_t* fmt, ...) noexcept;
void ErrorW(const wchar_t* fmt, ...) noexcept;

}  // namespace vro::log