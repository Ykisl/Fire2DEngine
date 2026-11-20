#include "D3D12RayTracingPipeline.h"
#include "D3D12Device.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace Fire2D::RHI::D3D12 {

namespace {

constexpr uint64_t kRecordSize  = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;          // 32
constexpr uint64_t kTableAlign  = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;   // 64

uint64_t AlignUp(uint64_t v, uint64_t a) { return (v + a - 1) & ~(a - 1); }

std::wstring Widen(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

D3D12_ROOT_PARAMETER Cbv(uint32_t reg, uint32_t space) {
    D3D12_ROOT_PARAMETER p{};
    p.ParameterType             = D3D12_ROOT_PARAMETER_TYPE_CBV;
    p.Descriptor.ShaderRegister = reg;
    p.Descriptor.RegisterSpace  = space;
    p.ShaderVisibility          = D3D12_SHADER_VISIBILITY_ALL;
    return p;
}

D3D12_ROOT_PARAMETER TableParam(const D3D12_DESCRIPTOR_RANGE* ranges, uint32_t count) {
    D3D12_ROOT_PARAMETER p{};
    p.ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    p.DescriptorTable.NumDescriptorRanges = count;
    p.DescriptorTable.pDescriptorRanges   = ranges;
    p.ShaderVisibility                    = D3D12_SHADER_VISIBILITY_ALL;
    return p;
}

} // namespace

D3D12RayTracingPipeline::D3D12RayTracingPipeline(D3D12Device& device, const RayTracingPipelineDesc& desc)
    : m_Device(device) {
    m_RayGenCount   = uint32_t(desc.rayGeneration.size());
    m_MissCount     = uint32_t(desc.miss.size());
    m_HitGroupCount = uint32_t(desc.hitGroups.size());
    if (!desc.library || desc.librarySize == 0 || m_RayGenCount == 0) {
        FIRE2D_ERROR("D3D12: ray tracing pipeline '" + std::string(desc.debugName) +
                     "' needs a DXIL library and at least one ray generation shader");
        return;
    }
    if (CreateRootSignature(desc) && CreateStateObject(desc)) CreateShaderTable(desc);
}

D3D12RayTracingPipeline::~D3D12RayTracingPipeline() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    // Список команд кадра может ещё ссылаться на state object и таблицу.
    if (m_StateObject)    m_Device.DeferRelease(ComPtr<IUnknown>(m_StateObject.Get()));
    if (m_RootSignature)  m_Device.DeferRelease(ComPtr<IUnknown>(m_RootSignature.Get()));
    if (m_Table.resource) m_Device.DeferRelease(ComPtr<IUnknown>(m_Table.resource.Get()));
}

bool D3D12RayTracingPipeline::CreateRootSignature(const RayTracingPipelineDesc& desc) {
    m_Layout.constantBuffers  = std::min(desc.constantBuffers,  kMaxRayTracingConstantBuffers);
    m_Layout.shaderResources  = std::min(desc.shaderResources,  kMaxRayTracingShaderResources);
    m_Layout.storageResources = std::min(desc.storageResources, kMaxRayTracingStorageResources);
    m_Layout.samplers         = std::min(desc.samplers,         kMaxRayTracingSamplers);

    std::vector<D3D12_ROOT_PARAMETER> params;
    D3D12_DESCRIPTOR_RANGE ranges[6] = {};   // адреса должны жить до сериализации
    for (uint32_t i = 0; i < m_Layout.constantBuffers; ++i) params.push_back(Cbv(i, 0));
    m_Layout.engineConstants = int(params.size()); params.push_back(Cbv(0, 1));
    m_Layout.lightConstants  = int(params.size()); params.push_back(Cbv(1, 1));

    uint32_t n = 0;
    if (m_Layout.shaderResources)
        ranges[n++] = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, m_Layout.shaderResources, 0, 0, 0 };
    if (m_Layout.storageResources)
        ranges[n++] = { D3D12_DESCRIPTOR_RANGE_TYPE_UAV, m_Layout.storageResources, 0, 0, m_Layout.shaderResources };
    if (n) { m_Layout.resourceTable = int(params.size()); params.push_back(TableParam(ranges, n)); }
    if (m_Layout.samplers) {
        ranges[n] = { D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, m_Layout.samplers, 0, 0, 0 };
        m_Layout.samplerTable = int(params.size()); params.push_back(TableParam(&ranges[n++], 1));
    }
    ranges[n] = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 1, 0 };
    m_Layout.globalsTable = int(params.size()); params.push_back(TableParam(&ranges[n++], 1));
    ranges[n] = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, UINT(-1), 0, 2, 0 };   // без границ
    m_Layout.bufferTable = int(params.size()); params.push_back(TableParam(&ranges[n++], 1));
    ranges[n] = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, UINT(-1), 0, 3, 0 };
    m_Layout.textureTable = int(params.size()); params.push_back(TableParam(&ranges[n++], 1));

    D3D12_STATIC_SAMPLER_DESC linear{};
    linear.Filter           = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    linear.AddressU         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    linear.AddressV         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    linear.AddressW         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    linear.MaxLOD           = D3D12_FLOAT32_MAX;
    linear.ShaderRegister   = 0;
    linear.RegisterSpace    = 1;
    linear.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rd{};
    rd.NumParameters     = UINT(params.size());
    rd.pParameters       = params.data();
    rd.NumStaticSamplers = 1;
    rd.pStaticSamplers   = &linear;
    ComPtr<ID3DBlob> blob, error;
    if (FAILED(GetApi().SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, blob.Put(), error.Put()))) {
        FIRE2D_ERROR(std::string("D3D12: ray tracing root signature: ") +
                     (error ? static_cast<const char*>(error->GetBufferPointer()) : "?"));
        return false;
    }
    return SUCCEEDED(m_Device.Native()->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                           __uuidof(ID3D12RootSignature),
                                                           reinterpret_cast<void**>(m_RootSignature.Put())));
}

bool D3D12RayTracingPipeline::CreateStateObject(const RayTracingPipelineDesc& desc) {
    std::vector<D3D12_STATE_SUBOBJECT> subs;
    subs.reserve(desc.hitGroups.size() + 4);

    D3D12_DXIL_LIBRARY_DESC lib{};
    lib.DXILLibrary = { desc.library, desc.librarySize };   // без списка - экспортируются все функции
    subs.push_back({ D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &lib });

    std::vector<std::wstring> names;
    names.reserve(desc.hitGroups.size() * 3);
    std::vector<D3D12_HIT_GROUP_DESC> groups(desc.hitGroups.size());
    auto import = [&](std::string_view s) -> LPCWSTR {
        if (s.empty()) return nullptr;
        names.push_back(Widen(s));
        return names.back().c_str();
    };
    for (std::size_t i = 0; i < desc.hitGroups.size(); ++i) {
        const RayTracingHitGroupDesc& h = desc.hitGroups[i];
        groups[i].HitGroupExport         = import(h.name);
        groups[i].Type                   = D3D12_HIT_GROUP_TYPE_TRIANGLES;
        groups[i].ClosestHitShaderImport = import(h.closestHit);
        groups[i].AnyHitShaderImport     = import(h.anyHit);
        subs.push_back({ D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP, &groups[i] });
    }

    D3D12_RAYTRACING_SHADER_CONFIG shaderConfig{ desc.maxPayloadSize, desc.maxAttributeSize };
    subs.push_back({ D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG, &shaderConfig });
    D3D12_GLOBAL_ROOT_SIGNATURE root{ m_RootSignature.Get() };
    subs.push_back({ D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE, &root });
    D3D12_RAYTRACING_PIPELINE_CONFIG pipelineConfig{ std::max(1u, desc.maxRecursionDepth) };
    subs.push_back({ D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG, &pipelineConfig });

    D3D12_STATE_OBJECT_DESC sd{};
    sd.Type          = D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE;
    sd.NumSubobjects = UINT(subs.size());
    sd.pSubobjects   = subs.data();
    const HRESULT hr = m_Device.Native5()->CreateStateObject(&sd, __uuidof(ID3D12StateObject),
                                                             reinterpret_cast<void**>(m_StateObject.Put()));
    if (FAILED(hr)) {
        FIRE2D_ERROR("D3D12: ray tracing pipeline '" + std::string(desc.debugName) + "' state object: " +
                     HrText(hr) + " (details with FIRE2D_D3D12_DEBUG=1)");
        m_StateObject.Reset();
        return false;
    }
    return true;
}

bool D3D12RayTracingPipeline::CreateShaderTable(const RayTracingPipelineDesc& desc) {
    auto props = m_StateObject.As<ID3D12StateObjectProperties>();
    if (!props) return false;

    m_MissOffset     = AlignUp(uint64_t(m_RayGenCount) * kTableAlign, kTableAlign);
    m_HitGroupOffset = AlignUp(m_MissOffset + uint64_t(m_MissCount) * kRecordSize, kTableAlign);
    m_TableSize      = std::max(kTableAlign, AlignUp(m_HitGroupOffset + uint64_t(m_HitGroupCount) * kRecordSize, kTableAlign));
    std::vector<uint8_t> table(m_TableSize, 0);
    auto put = [&](std::string_view name, uint64_t offset, const char* kind) {
        const void* id = props->GetShaderIdentifier(Widen(name).c_str());
        if (!id) {
            FIRE2D_ERROR("D3D12: ray tracing pipeline '" + std::string(desc.debugName) + "': no " + kind +
                         " export '" + std::string(name) + "'");
            return false;
        }
        std::memcpy(table.data() + offset, id, kRecordSize);
        return true;
    };
    for (uint32_t i = 0; i < m_RayGenCount; ++i)
        if (!put(desc.rayGeneration[i], uint64_t(i) * kTableAlign, "ray generation")) return false;
    for (uint32_t i = 0; i < m_MissCount; ++i)
        if (!put(desc.miss[i], m_MissOffset + i * kRecordSize, "miss")) return false;
    for (uint32_t i = 0; i < m_HitGroupCount; ++i)
        if (!put(desc.hitGroups[i].name, m_HitGroupOffset + i * kRecordSize, "hit group")) return false;

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = m_TableSize; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(m_Device.Native()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd,
                                                         D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource),
                                                         reinterpret_cast<void**>(m_Table.resource.Put()))))
        return false;
    m_Table.state = D3D12_RESOURCE_STATE_COMMON;
    const UploadAllocation a = m_Device.Upload(m_TableSize, kTableAlign);
    if (!a.cpu) { m_Table.resource.Reset(); return false; }
    std::memcpy(a.cpu, table.data(), m_TableSize);
    m_Device.Transition(m_Table, D3D12_RESOURCE_STATE_COPY_DEST);
    m_Device.List()->CopyBufferRegion(m_Table.resource.Get(), 0, a.resource, a.offset, m_TableSize);
    m_Device.Transition(m_Table, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    return true;
}

D3D12_DISPATCH_RAYS_DESC D3D12RayTracingPipeline::DispatchDesc(uint32_t rayGeneration, uint32_t width,
                                                               uint32_t height, uint32_t depth) const {
    const D3D12_GPU_VIRTUAL_ADDRESS base = m_Table.resource->GetGPUVirtualAddress();
    D3D12_DISPATCH_RAYS_DESC d{};
    d.RayGenerationShaderRecord = { base + uint64_t(rayGeneration) * kTableAlign, kRecordSize };
    d.MissShaderTable           = { base + m_MissOffset, uint64_t(m_MissCount) * kRecordSize, kRecordSize };
    d.HitGroupTable             = { base + m_HitGroupOffset, uint64_t(m_HitGroupCount) * kRecordSize, kRecordSize };
    d.Width  = width;
    d.Height = height;
    d.Depth  = depth;
    return d;
}

} // namespace Fire2D::RHI::D3D12
