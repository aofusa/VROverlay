#pragma once

#include <d3d12.h>
#include <wrl/client.h>

#include <cstddef>
#include <filesystem>
#include <vector>

namespace vro {

class ShaderCompiler {
public:
    static bool LoadCSO(
        const std::filesystem::path& path,
        Microsoft::WRL::ComPtr<ID3DBlob>& out);

    static bool LoadCSOFromMemory(
        const void* data,
        size_t size,
        Microsoft::WRL::ComPtr<ID3DBlob>& out);

    static bool CreateComputePSO(
        ID3D12Device* device,
        const Microsoft::WRL::ComPtr<ID3DBlob>& cs_blob,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& out);

    static bool CreateGraphicsPSO(
        ID3D12Device* device,
        const Microsoft::WRL::ComPtr<ID3DBlob>& ps_blob,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& out);
};

}  // namespace vro