#include "GPU/ShaderCompiler.h"

#include <d3dcompiler.h>
#include <fstream>

namespace vro {

bool ShaderCompiler::LoadCSOFromMemory(
    const void* data,
    const size_t size,
    Microsoft::WRL::ComPtr<ID3DBlob>& out) {
    if (!data || size == 0) {
        return false;
    }
    return SUCCEEDED(D3DCreateBlob(size, &out)) &&
           memcpy_s(out->GetBufferPointer(), out->GetBufferSize(), data, size) == 0;
}

bool ShaderCompiler::LoadCSO(
    const std::filesystem::path& path,
    Microsoft::WRL::ComPtr<ID3DBlob>& out) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    const auto size = file.tellg();
    file.seekg(0);
    std::vector<char> data(static_cast<size_t>(size));
    if (!file.read(data.data(), size)) {
        return false;
    }
    return LoadCSOFromMemory(data.data(), data.size(), out);
}

bool ShaderCompiler::CreateComputePSO(
    ID3D12Device* device,
    const Microsoft::WRL::ComPtr<ID3DBlob>& cs_blob,
    Microsoft::WRL::ComPtr<ID3D12PipelineState>& out) {
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = nullptr;
    desc.CS = {cs_blob->GetBufferPointer(), cs_blob->GetBufferSize()};
    return SUCCEEDED(device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&out)));
}

bool ShaderCompiler::CreateGraphicsPSO(
    ID3D12Device* device,
    const Microsoft::WRL::ComPtr<ID3DBlob>& ps_blob,
    Microsoft::WRL::ComPtr<ID3D12PipelineState>& out) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = nullptr;
    desc.PS = {ps_blob->GetBufferPointer(), ps_blob->GetBufferSize()};
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.SampleMask = UINT_MAX;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    return SUCCEEDED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&out)));
}

}  // namespace vro