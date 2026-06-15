#pragma once

#include <cstddef>
#include <cstdint>

namespace vro {

struct EmbeddedBlob {
    const uint8_t* data = nullptr;
    size_t size = 0;
};

struct EmbeddedShaders {
    EmbeddedBlob transparency_cs;
    EmbeddedBlob overlay_ps;
    EmbeddedBlob wrist_hud_ms;
};

[[nodiscard]] const EmbeddedShaders& GetEmbeddedShaders() noexcept;

}  // namespace vro