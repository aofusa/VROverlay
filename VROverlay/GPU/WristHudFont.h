#pragma once

#include <cstdint>

namespace vro::wristfont {

[[nodiscard]] const uint8_t* PatternForLetter(wchar_t ch) noexcept;

}  // namespace vro::wristfont