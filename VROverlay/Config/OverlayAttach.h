#pragma once

#include "Config/ConfigManager.h"

#include <cstdint>
#include <string_view>

namespace vro {

[[nodiscard]] bool ParseHandAttach(std::wstring_view value, HandAttachMode& out) noexcept;
[[nodiscard]] const wchar_t* HandAttachToString(HandAttachMode mode) noexcept;
[[nodiscard]] HandAttachMode CycleHandAttachMode(HandAttachMode mode) noexcept;

[[nodiscard]] bool HandAttachUsesLeftController(HandAttachMode mode) noexcept;
[[nodiscard]] bool HandAttachUsesRightController(HandAttachMode mode) noexcept;
[[nodiscard]] bool HandAttachIsWorldFixed(HandAttachMode mode) noexcept;
[[nodiscard]] bool HandAttachIsHeadAnchored(HandAttachMode mode) noexcept;
[[nodiscard]] float WidthForAttachMode(HandAttachMode mode) noexcept;

}  // namespace vro