#include "GPU/TransparencyProcessor.h"
#include "GPU/ShaderCompiler.h"
#include "include/EmbeddedShaders.h"

namespace vro {
namespace {

struct PushConstants {
    uint32_t src_idx;
    uint32_t dst_idx;
    float alpha;
    uint32_t pad;
};

}  // namespace

TransparencyProcessor::TransparencyProcessor(D3D12Device& device) : device_(device) {}

bool TransparencyProcessor::Initialize() {
    if (!CreateRootSignature()) {
        return false;
    }
    if (!CreatePipeline()) {
        return false;
    }

    auto* d3d = device_.Device();
    if (FAILED(d3d->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_COMPUTE, IID_PPV_ARGS(&cmd_alloc_)))) {
        return false;
    }
    if (FAILED(d3d->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_COMPUTE, cmd_alloc_.Get(), pso_.Get(),
            IID_PPV_ARGS(&cmd_list_)))) {
        return false;
    }
    cmd_list_->Close();

    D3D12_DESCRIPTOR_HEAP_DESC heap_desc{};
    heap_desc.NumDescriptors = 2;
    heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(d3d->CreateDescriptorHeap(&heap_desc, IID_PPV_ARGS(&srv_uav_heap_)))) {
        return false;
    }
    descriptor_size_ = d3d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    if (FAILED(d3d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) {
        return false;
    }
    fence_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return fence_event_ != nullptr;
}

void TransparencyProcessor::Shutdown() {
    if (fence_event_) {
        CloseHandle(fence_event_);
        fence_event_ = nullptr;
    }
    fence_.Reset();
    srv_uav_heap_.Reset();
    cmd_list_.Reset();
    cmd_alloc_.Reset();
    pso_.Reset();
    root_sig_.Reset();
}

bool TransparencyProcessor::CreateRootSignature() {
    const D3D12_DESCRIPTOR_RANGE ranges[2] = {
        {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE},
        {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 1, D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE},
    };
    const D3D12_ROOT_PARAMETER params[2] = {
        {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE,
         .DescriptorTable = {.NumDescriptorRanges = 2, .pDescriptorRanges = ranges},
         .ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL},
        {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS,
         .Constants = {.ShaderRegister = 0, .RegisterSpace = 0, .Num32BitValues = 4},
         .ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL},
    };
    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.NumParameters = 2;
    desc.pParameters = params;
    desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    Microsoft::WRL::ComPtr<ID3DBlob> error;
    if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error))) {
        return false;
    }
    return SUCCEEDED(device_.Device()->CreateRootSignature(
        0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_sig_)));
}

bool TransparencyProcessor::CreatePipeline() {
    const auto& embedded = GetEmbeddedShaders();
    Microsoft::WRL::ComPtr<ID3DBlob> cs;
    if (!ShaderCompiler::LoadCSOFromMemory(
            embedded.transparency_cs.data, embedded.transparency_cs.size, cs)) {
        return false;
    }
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = root_sig_.Get();
    desc.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
    return SUCCEEDED(device_.Device()->CreateComputePipelineState(&desc, IID_PPV_ARGS(&pso_)));
}

void TransparencyProcessor::Transition(
    ID3D12GraphicsCommandList* cmd,
    ID3D12Resource* res,
    D3D12_RESOURCE_STATES before,
    D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = res;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    cmd->ResourceBarrier(1, &barrier);
}

bool TransparencyProcessor::Process(
    ID3D12Resource* src,
    ID3D12Resource* dst,
    float alpha,
    uint32_t width,
    uint32_t height) {
    if (!src || !dst) {
        return false;
    }

    const D3D12_RESOURCE_DESC dst_desc = dst->GetDesc();
    const uint32_t proc_w = (std::min)(width, static_cast<uint32_t>(dst_desc.Width));
    const uint32_t proc_h = (std::min)(height, static_cast<uint32_t>(dst_desc.Height));
    if (proc_w == 0 || proc_h == 0) {
        return false;
    }

    cmd_alloc_->Reset();
    cmd_list_->Reset(cmd_alloc_.Get(), pso_.Get());
    cmd_list_->SetComputeRootSignature(root_sig_.Get());
    cmd_list_->SetPipelineState(pso_.Get());
    cmd_list_->SetDescriptorHeaps(1, srv_uav_heap_.GetAddressOf());

    auto cpu_base = srv_uav_heap_->GetCPUDescriptorHandleForHeapStart();
    auto gpu_base = srv_uav_heap_->GetGPUDescriptorHandleForHeapStart();

    D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc{};
    srv_desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv_desc.Texture2D.MipLevels = 1;
    device_.Device()->CreateShaderResourceView(src, &srv_desc, cpu_base);

    auto uav_cpu = cpu_base;
    uav_cpu.ptr += descriptor_size_;
    D3D12_UNORDERED_ACCESS_VIEW_DESC uav_desc{};
    uav_desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    uav_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    device_.Device()->CreateUnorderedAccessView(dst, nullptr, &uav_desc, uav_cpu);

    Transition(cmd_list_.Get(), src, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    Transition(cmd_list_.Get(), dst, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

    cmd_list_->SetComputeRootDescriptorTable(0, gpu_base);
    const PushConstants pc{0, 0, alpha, 0};
    cmd_list_->SetComputeRoot32BitConstants(1, 4, &pc, 0);

    const uint32_t gx = (proc_w + 31) / 32;
    const uint32_t gy = (proc_h + 31) / 32;
    cmd_list_->Dispatch(gx, gy, 1);

    Transition(cmd_list_.Get(), src, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
    Transition(cmd_list_.Get(), dst, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);

    cmd_list_->Close();

    ID3D12CommandList* lists[] = {cmd_list_.Get()};
    device_.ComputeQueue()->ExecuteCommandLists(1, lists);

    ++fence_value_;
    device_.ComputeQueue()->Signal(fence_.Get(), fence_value_);
    if (fence_->GetCompletedValue() < fence_value_) {
        fence_->SetEventOnCompletion(fence_value_, fence_event_);
        WaitForSingleObject(fence_event_, INFINITE);
    }
    return true;
}

}  // namespace vro