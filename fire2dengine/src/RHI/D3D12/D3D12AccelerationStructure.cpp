#include "D3D12AccelerationStructure.h"
#include "D3D12Buffer.h"
#include "D3D12Device.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace Fire2D::RHI::D3D12 {

namespace {

D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS BuildFlags(uint32_t f) {
    auto out = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE;
    if (f & AccelerationStructureBuild_PreferFastTrace)
        out |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    else if (f & AccelerationStructureBuild_PreferFastBuild)   // взаимоисключающие - trace важнее
        out |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
    if (f & AccelerationStructureBuild_AllowUpdate)
        out |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE;
    if (f & AccelerationStructureBuild_MinimizeMemory)
        out |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_MINIMIZE_MEMORY;
    return out;
}

ComPtr<ID3D12Resource> CreateUavBuffer(ID3D12Device* device, uint64_t size, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension        = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width            = std::max<uint64_t>(size, 256);
    rd.Height           = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels        = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout           = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Flags            = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ComPtr<ID3D12Resource> out;
    const HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr,
                                                       __uuidof(ID3D12Resource), reinterpret_cast<void**>(out.Put()));
    if (FAILED(hr)) FIRE2D_ERROR("D3D12: acceleration structure buffer (" + std::to_string(size) + " bytes): " + HrText(hr));
    return out;
}

} // namespace

D3D12AccelerationStructure::D3D12AccelerationStructure(D3D12Device& device, AccelerationStructureLevel level,
                                                       uint32_t flags, uint32_t capacity)
    : m_Device(device), m_Level(level), m_Flags(flags), m_Capacity(capacity) {}

D3D12AccelerationStructure::~D3D12AccelerationStructure() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    if (m_Result)  m_Device.DeferRelease(ComPtr<IUnknown>(m_Result.Get()));
    if (m_Scratch) m_Device.DeferRelease(ComPtr<IUnknown>(m_Scratch.Get()));
}

D3D12_GPU_VIRTUAL_ADDRESS D3D12AccelerationStructure::Address() const {
    return m_Result ? m_Result->GetGPUVirtualAddress() : 0;
}

bool D3D12AccelerationStructure::Reserve(uint64_t resultSize, uint64_t scratchSize) {
    if (!m_Result || m_ResultSize < resultSize) {
        if (m_Result) m_Device.DeferRelease(ComPtr<IUnknown>(m_Result.Get()));
        m_Result = CreateUavBuffer(m_Device.Native(), resultSize,
                                   D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        m_ResultSize = m_Result ? resultSize : 0;
        m_Built      = false;   // новый буфер - обновлять нечего
    }
    if (!m_Scratch || m_ScratchSize < scratchSize) {
        if (m_Scratch) m_Device.DeferRelease(ComPtr<IUnknown>(m_Scratch.Get()));
        // Буфер создаётся в COMMON (другое начальное состояние D3D12 игнорирует) и
        // неявно переходит в UNORDERED_ACCESS при сборке.
        m_Scratch = CreateUavBuffer(m_Device.Native(), scratchSize, D3D12_RESOURCE_STATE_COMMON);
        m_ScratchSize = m_Scratch ? scratchSize : 0;
    }
    return m_Result && m_Scratch;
}

void D3D12AccelerationStructure::UavBarrier() {
    // Все UAV-доступы: и результат, и scratch (повторная сборка того же TLAS в кадре).
    D3D12_RESOURCE_BARRIER b{};
    b.Type          = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource = nullptr;
    m_Device.List()->ResourceBarrier(1, &b);
}

bool D3D12AccelerationStructure::BuildBottom(std::span<const RayTracingGeometryDesc> geometries) {
    std::vector<D3D12_RAYTRACING_GEOMETRY_DESC> geos;
    geos.reserve(geometries.size());
    for (const RayTracingGeometryDesc& g : geometries) {
        auto* vb = static_cast<D3D12Buffer*>(g.vertexBuffer);
        if (!vb || g.vertexCount == 0 || g.vertexStride < 12) {
            FIRE2D_ERROR("D3D12: BLAS geometry without vertices (need float3 positions, stride >= 12)");
            return false;
        }
        D3D12_RAYTRACING_GEOMETRY_DESC d{};
        d.Type  = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        d.Flags = g.opaque ? D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE : D3D12_RAYTRACING_GEOMETRY_FLAG_NONE;
        auto& t = d.Triangles;
        t.VertexBuffer.StartAddress  = vb->Address() + g.vertexOffset;
        t.VertexBuffer.StrideInBytes = g.vertexStride;
        t.VertexFormat               = DXGI_FORMAT_R32G32B32_FLOAT;
        t.VertexCount                = g.vertexCount;
        if (auto* ib = static_cast<D3D12Buffer*>(g.indexBuffer)) {
            const uint32_t indexSize = g.indexFormat == IndexFormat::UInt16 ? 2 : 4;
            t.IndexBuffer = ib->Address() + uint64_t(g.firstIndex) * indexSize;
            t.IndexFormat = g.indexFormat == IndexFormat::UInt16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT;
            t.IndexCount  = g.indexCount - g.indexCount % 3;
        }
        geos.push_back(d);
    }

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
    in.Type           = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    in.Flags          = BuildFlags(m_Flags & ~AccelerationStructureBuild_AllowUpdate);
    in.NumDescs       = UINT(geos.size());
    in.DescsLayout    = D3D12_ELEMENTS_LAYOUT_ARRAY;
    in.pGeometryDescs = geos.data();
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
    m_Device.Native5()->GetRaytracingAccelerationStructurePrebuildInfo(&in, &info);
    if (info.ResultDataMaxSizeInBytes == 0 || !Reserve(info.ResultDataMaxSizeInBytes, info.ScratchDataSizeInBytes))
        return false;

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC bd{};
    bd.Inputs                           = in;
    bd.DestAccelerationStructureData    = m_Result->GetGPUVirtualAddress();
    bd.ScratchAccelerationStructureData = m_Scratch->GetGPUVirtualAddress();
    m_Device.List4()->BuildRaytracingAccelerationStructure(&bd, 0, nullptr);
    UavBarrier();
    // Scratch BLAS нужен только на сборку: отпустить, когда GPU закончит кадр.
    m_Device.DeferRelease(ComPtr<IUnknown>(m_Scratch.Get()));
    m_Scratch.Reset();
    m_ScratchSize = 0;
    m_Count = uint32_t(geos.size());
    m_Built = true;
    return true;
}

bool D3D12AccelerationStructure::BuildTop(std::span<const RayTracingInstance> instances) {
    std::vector<D3D12_RAYTRACING_INSTANCE_DESC> descs;
    descs.reserve(instances.size());
    for (const RayTracingInstance& inst : instances) {
        auto* blas = static_cast<D3D12AccelerationStructure*>(inst.bottomLevel);
        if (!blas || blas->Level() != AccelerationStructureLevel::Bottom || !blas->Built()) continue;
        D3D12_RAYTRACING_INSTANCE_DESC d{};
        std::memcpy(d.Transform, inst.transform, sizeof d.Transform);
        d.InstanceID                          = inst.instanceID & 0xFFFFFF;
        d.InstanceMask                        = inst.mask;
        d.InstanceContributionToHitGroupIndex = inst.hitGroupIndex & 0xFFFFFF;
        UINT flags = D3D12_RAYTRACING_INSTANCE_FLAG_NONE;
        if (inst.flags & RayTracingInstance_TriangleCullDisable)   flags |= D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE;
        if (inst.flags & RayTracingInstance_FrontCounterClockwise) flags |= D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_FRONT_COUNTERCLOCKWISE;
        if (inst.flags & RayTracingInstance_ForceOpaque)           flags |= D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_OPAQUE;
        if (inst.flags & RayTracingInstance_ForceNonOpaque)        flags |= D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_NON_OPAQUE;
        d.Flags                 = flags;
        d.AccelerationStructure = blas->Address();
        descs.push_back(d);
    }
    if (descs.size() != instances.size())
        FIRE2D_WARN("D3D12: TLAS skipped " + std::to_string(instances.size() - descs.size()) +
                    " instance(s) without a built bottom-level structure");

    const uint32_t count = uint32_t(descs.size());
    if (count > m_Capacity) m_Capacity = std::max(count, m_Capacity * 2);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
    in.Type        = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    in.Flags       = BuildFlags(m_Flags);
    in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    in.NumDescs    = m_Capacity;   // размеры - под ёмкость, чтобы не пересоздавать каждый кадр
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
    m_Device.Native5()->GetRaytracingAccelerationStructurePrebuildInfo(&in, &info);
    if (!Reserve(info.ResultDataMaxSizeInBytes,
                 std::max(info.ScratchDataSizeInBytes, info.UpdateScratchDataSizeInBytes)))
        return false;

    in.NumDescs = count;
    if (count > 0) {
        const uint64_t bytes = uint64_t(count) * sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
        const UploadAllocation a = m_Device.Upload(bytes, D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT);
        if (!a.cpu) return false;
        std::memcpy(a.cpu, descs.data(), bytes);
        in.InstanceDescs = a.gpu;
    }
    const bool update = (m_Flags & AccelerationStructureBuild_AllowUpdate) && m_Built && count == m_Count;
    if (update) in.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC bd{};
    bd.Inputs                           = in;
    bd.DestAccelerationStructureData    = m_Result->GetGPUVirtualAddress();
    bd.SourceAccelerationStructureData  = update ? m_Result->GetGPUVirtualAddress() : 0;
    bd.ScratchAccelerationStructureData = m_Scratch->GetGPUVirtualAddress();
    UavBarrier();   // предыдущий DispatchRays кадра мог ещё читать структуру
    m_Device.List4()->BuildRaytracingAccelerationStructure(&bd, 0, nullptr);
    UavBarrier();
    m_Count = count;
    m_Built = true;
    return true;
}

} // namespace Fire2D::RHI::D3D12
