#include "GPU/ShaderCompiler.h"
#include "include/EmbeddedShaders.h"

#include <cstdio>

namespace {

int expect(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        return 1;
    }
    return 0;
}

}  // namespace

int test_embedded_shaders() {
    int failed = 0;
    const auto& shaders = vro::GetEmbeddedShaders();

    failed += expect(shaders.transparency_cs.data != nullptr, "transparency cs ptr");
    failed += expect(shaders.transparency_cs.size > 100, "transparency cs size");
    failed += expect(shaders.overlay_ps.data != nullptr, "overlay ps ptr");
    failed += expect(shaders.overlay_ps.size > 100, "overlay ps size");
    failed += expect(shaders.wrist_hud_ms.data != nullptr, "wrist hud ptr");
    failed += expect(shaders.wrist_hud_ms.size > 100, "wrist hud size");

    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    failed += expect(
        vro::ShaderCompiler::LoadCSOFromMemory(
            shaders.transparency_cs.data, shaders.transparency_cs.size, blob),
        "LoadCSOFromMemory transparency");
    failed += expect(blob && blob->GetBufferSize() == shaders.transparency_cs.size, "blob size match");

    if (failed == 0) {
        std::printf("PASS: embedded_shaders\n");
    }
    return failed > 0 ? 1 : 0;
}