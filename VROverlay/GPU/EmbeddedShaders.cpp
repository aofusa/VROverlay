#include "include/EmbeddedShaders.h"

#include "overlay_ps_gen.cpp"
#include "transparency_cs_gen.cpp"
#include "wrist_hud_ms_gen.cpp"

namespace vro {

const EmbeddedShaders& GetEmbeddedShaders() noexcept {
    static const EmbeddedShaders shaders{
        .transparency_cs =
            {.data = embedded::transparency_cs_data, .size = embedded::transparency_cs_size},
        .overlay_ps = {.data = embedded::overlay_ps_data, .size = embedded::overlay_ps_size},
        .wrist_hud_ms = {.data = embedded::wrist_hud_ms_data, .size = embedded::wrist_hud_ms_size},
    };
    return shaders;
}

}  // namespace vro