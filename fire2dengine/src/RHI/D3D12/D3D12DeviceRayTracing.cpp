// D3D12Device: трассировка лучей (DXR) - уровень поддержки, ускоряющие
// структуры, конвейеры, запуск лучей. Корневая сигнатура и таблица шейдеров -
// D3D12RayTracingPipeline, сборка структур - D3D12AccelerationStructure.

#include "D3D12AccelerationStructure.h"
#include "D3D12Buffer.h"
#include "D3D12Device.h"
#include "D3D12Formats.h"
#include "D3D12RayTracingPipeline.h"
#include "D3D12Texture.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace Fire2D::RHI::D3D12 {

namespace {

constexpr D3D12_RESOURCE_STATES kShaderRead =
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

D3D12_CPU_DESCRIPTOR_HANDLE Offset(D3D12_CPU_DESCRIPTOR_HANDLE h, uint32_t index, uint32_t increment) {
    return { h.ptr + std::size_t(index) * increment };
}

} // namespace

void D3D12Device::InitRayTracing() {
    m_RayTracingTier = D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
    // FIRE2D_RAYTRACING=0 - выключить (проверка запасного пути на RT-железе).
    if (const char* env = std::getenv("FIRE2D_RAYTRACING"); env && std::strcmp(env, "0") == 0) {
        FIRE2D_INFO("D3D12: ray tracing disabled (FIRE2D_RAYTRACING=0)");
        return;
    }
    m_Device5 = m_Device.As<ID3D12Device5>();
    m_List4   = m_List.As<ID3D12GraphicsCommandList4>();
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};
    D3D12_FEATURE_DATA_SHADER_MODEL   sm{ D3D_SHADER_MODEL_6_3 };
    const bool ok = m_Device5 && m_List4 &&
                    SUCCEEDED(m_Device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &o5, sizeof o5)) &&
                    SUCCEEDED(m_Device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) &&
                    sm.HighestShaderModel >= D3D_SHADER_MODEL_6_3 &&
                    o5.RaytracingTier >= D3D12_RAYTRACING_TIER_1_0;
    if (!ok) {
        m_Device5.Reset();
        m_List4.Reset();
        FIRE2D_INFO("D3D12: hardware ray tracing not supported");
        return;
    }
    m_RayTracingTier = o5.RaytracingTier;
    FIRE2D_INFO(std::string("D3D12: hardware ray tracing (DXR ") +
                (m_RayTracingTier >= D3D12_RAYTRACING_TIER_1_1 ? "1.1)" : "1.0)"));
}

std::unique_ptr<IAccelerationStructure> D3D12Device::CreateBottomLevelAS(const BottomLevelASDesc& desc) {
    if (!m_Device5 || m_DeviceLost || desc.geometries.empty()) return nullptr;
    auto as = std::make_unique<D3D12AccelerationStructure>(*this, AccelerationStructureLevel::Bottom, desc.flags, 0);
    if (!as->BuildBottom(desc.geometries)) {
        FIRE2D_ERROR("D3D12: bottom-level acceleration structure '" + std::string(desc.debugName) + "' failed");
        return nullptr;
    }
    return as;
}

std::unique_ptr<IAccelerationStructure> D3D12Device::CreateTopLevelAS(const TopLevelASDesc& desc) {
    if (!m_Device5 || m_DeviceLost) return nullptr;
    return std::make_unique<D3D12AccelerationStructure>(*this, AccelerationStructureLevel::Top, desc.flags,
                                                        std::max(1u, desc.maxInstances));
}

void D3D12Device::BuildTopLevelAS(IAccelerationStructure* tlas, std::span<const RayTracingInstance> instances) {
    auto* as = static_cast<D3D12AccelerationStructure*>(tlas);
    if (!as || !m_Device5 || m_DeviceLost) return;
    if (as->Level() != AccelerationStructureLevel::Top) {
        FIRE2D_ERROR("D3D12: BuildTopLevelAS on a bottom-level structure");
        return;
    }
    as->BuildTop(instances);
}

std::unique_ptr<IRayTracingPipeline> D3D12Device::CreateRayTracingPipeline(const RayTracingPipelineDesc& desc) {
    if (!m_Device5 || m_DeviceLost) return nullptr;
    auto pipeline = std::make_unique<D3D12RayTracingPipeline>(*this, desc);
    return pipeline->Valid() ? std::move(pipeline) : nullptr;
}

// ---- Таблицы дескрипторов ---------------------------------------------------

void D3D12Device::WriteNullBufferSrv(D3D12_CPU_DESCRIPTOR_HANDLE dest, bool structured) {
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.ViewDimension           = D3D12_SRV_DIMENSION_BUFFER;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Buffer.NumElements      = 1;
    if (structured) {
        sd.Format                     = DXGI_FORMAT_UNKNOWN;
        sd.Buffer.StructureByteStride = 16;
    } else {
        sd.Format       = DXGI_FORMAT_R32_TYPELESS;
        sd.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    }
    m_Device->CreateShaderResourceView(nullptr, &sd, dest);
}

void D3D12Device::WriteSceneSrv(IAccelerationStructure* scene, D3D12_CPU_DESCRIPTOR_HANDLE dest) {
    auto* as = static_cast<D3D12AccelerationStructure*>(scene);
    if (!as || as->Level() != AccelerationStructureLevel::Top || !as->Built()) {
        // Пустая сцена: все лучи промахиваются (а не неопределённое поведение).
        if (!m_EmptyScene) {
            m_EmptyScene = std::make_unique<D3D12AccelerationStructure>(*this, AccelerationStructureLevel::Top,
                                                                        AccelerationStructureBuild_PreferFastTrace, 1);
            m_EmptyScene->BuildTop({});
        }
        as = m_EmptyScene.get();
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.ViewDimension                            = D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE;
    sd.Shader4ComponentMapping                  = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.RaytracingAccelerationStructure.Location = as->Address();
    m_Device->CreateShaderResourceView(nullptr, &sd, dest);
}

void D3D12Device::WriteRayTracingResource(const RayTracingResource& r, D3D12_CPU_DESCRIPTOR_HANDLE dest) {
    switch (r.type) {
        case RayTracingResourceType::AccelerationStructure:
            WriteSceneSrv(r.accelerationStructure, dest);   // пусто - пустая сцена
            return;
        case RayTracingResourceType::Buffer: {
            auto* b = static_cast<D3D12Buffer*>(r.buffer);
            if (!b || !b->WriteSrv(dest, /*raw*/ b->Stride() == 0))
                WriteNullBufferSrv(dest, !b || b->Stride() != 0);
            return;
        }
        case RayTracingResourceType::Texture: {
            auto* t = static_cast<D3D12Texture*>(r.texture);
            m_Device->CopyDescriptorsSimple(1, dest, t ? t->Srv() : m_NullSrv, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            return;
        }
    }
}

// ---- Запуск -----------------------------------------------------------------

void D3D12Device::DispatchRays(const RayTracingDispatchDesc& desc) {
    auto* p = static_cast<D3D12RayTracingPipeline*>(desc.pipeline);
    if (!m_List4 || m_DeviceLost || !p || !p->Valid()) return;
    if (desc.width == 0 || desc.height == 0 || desc.depth == 0) return;
    if (desc.rayGeneration >= p->RayGenerationCount()) {
        FIRE2D_ERROR("D3D12: DispatchRays: ray generation index " + std::to_string(desc.rayGeneration) +
                     " out of range");
        return;
    }
    const D3D12RayTracingPipeline::RootLayout& L = p->Layout();
    const uint32_t inc = m_SrvRing.Increment();

    // Сэмплеры - первыми: переполнение их кучи пересоздаёт список команд.
    D3D12_GPU_DESCRIPTOR_HANDLE samplerTable{};
    if (L.samplers) {
        std::array<uint32_t, kMaxTextureUnits> keys{};
        for (uint32_t i = 0; i < L.samplers && i < desc.samplers.size(); ++i) {
            const SamplerDesc& s = desc.samplers[i];
            keys[i] = SamplerKey(s.minFilter, s.magFilter, s.mipmaps, s.wrapU, s.wrapV);
        }
        samplerTable = SamplerTable(keys, L.samplers);
    }
    BindListState();

    auto allocate = [&](uint32_t count, D3D12_CPU_DESCRIPTOR_HANDLE& cpu, D3D12_GPU_DESCRIPTOR_HANDLE& gpu) {
        if (m_SrvRing.Allocate(count, cpu, gpu)) return true;
        FIRE2D_ERROR("D3D12: descriptor ring exhausted (too many ray dispatches / draws in one frame)");
        return false;
    };

    // space0: t0.. затем u0.. одной таблицей.
    D3D12_GPU_DESCRIPTOR_HANDLE resourceTable{};
    if (L.resourceTable >= 0) {
        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
        if (!allocate(L.shaderResources + L.storageResources, cpu, resourceTable)) return;
        for (uint32_t i = 0; i < L.shaderResources; ++i)
            WriteRayTracingResource(i < desc.shaderResources.size() ? desc.shaderResources[i] : RayTracingResource{},
                                    Offset(cpu, i, inc));
        for (uint32_t i = 0; i < L.storageResources; ++i) {
            const D3D12_CPU_DESCRIPTOR_HANDLE dest = Offset(cpu, L.shaderResources + i, inc);
            auto* t = i < desc.storageTextures.size() ? static_cast<D3D12Texture*>(desc.storageTextures[i]) : nullptr;
            if (t && !t->RandomWrite())
                FIRE2D_ERROR("D3D12: DispatchRays: storage texture u" + std::to_string(i) +
                             " was created without randomWrite");
            if (!t || !t->WriteUav(dest)) {
                D3D12_UNORDERED_ACCESS_VIEW_DESC ud{};
                ud.Format        = DXGI_FORMAT_R8G8B8A8_UNORM;
                ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                m_Device->CreateUnorderedAccessView(nullptr, nullptr, &ud, dest);
            }
        }
    }

    // space1: сцена + буферы данных; space2/space3 - массивы без границ.
    const RayTracingGlobalBindings& g = desc.globals;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
    D3D12_GPU_DESCRIPTOR_HANDLE globalsTable{}, bufferTable{}, textureTable{};
    if (!allocate(4, cpu, globalsTable)) return;
    WriteSceneSrv(g.scene, cpu);
    IBuffer* data[3] = { g.instances, g.geometries, g.materials };
    for (uint32_t i = 0; i < 3; ++i) {
        auto* b = static_cast<D3D12Buffer*>(data[i]);
        if (!b || !b->WriteSrv(Offset(cpu, 1 + i, inc), false)) WriteNullBufferSrv(Offset(cpu, 1 + i, inc), true);
    }
    const uint32_t bufferCount = std::max<uint32_t>(1, uint32_t(g.buffers.size()));
    if (!allocate(bufferCount, cpu, bufferTable)) return;
    for (uint32_t i = 0; i < bufferCount; ++i) {
        auto* b = i < g.buffers.size() ? static_cast<D3D12Buffer*>(g.buffers[i]) : nullptr;
        if (!b || !b->WriteSrv(Offset(cpu, i, inc), true)) WriteNullBufferSrv(Offset(cpu, i, inc), false);
    }
    const uint32_t textureCount = std::max<uint32_t>(1, uint32_t(g.textures.size()));
    if (!allocate(textureCount, cpu, textureTable)) return;
    for (uint32_t i = 0; i < textureCount; ++i) {
        auto* t = i < g.textures.size() ? static_cast<D3D12Texture*>(g.textures[i]) : nullptr;
        m_Device->CopyDescriptorsSimple(1, Offset(cpu, i, inc), t ? t->Srv() : m_NullSrv,
                                        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }

    // Состояния: выходы - UAV, читаемые текстуры - чтение шейдером.
    for (uint32_t i = 0; i < L.storageResources && i < desc.storageTextures.size(); ++i)
        if (auto* t = static_cast<D3D12Texture*>(desc.storageTextures[i]); t && t->RandomWrite())
            Transition(t->Resource(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    for (uint32_t i = 0; i < L.shaderResources && i < desc.shaderResources.size(); ++i)
        if (auto* t = static_cast<D3D12Texture*>(desc.shaderResources[i].texture))
            Transition(t->Resource(), kShaderRead);
    for (ITexture* tex : g.textures)
        if (auto* t = static_cast<D3D12Texture*>(tex)) Transition(t->Resource(), kShaderRead);
    Transition(p->Table(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

    auto cbv = [&](IBuffer* buffer) {
        D3D12_GPU_VIRTUAL_ADDRESS addr = buffer ? static_cast<D3D12Buffer*>(buffer)->Address() : 0;
        return addr ? addr : m_NullConstants.resource->GetGPUVirtualAddress();
    };
    ID3D12GraphicsCommandList4* list = m_List4.Get();
    list->SetComputeRootSignature(p->RootSignature());
    for (uint32_t i = 0; i < L.constantBuffers; ++i)
        list->SetComputeRootConstantBufferView(i, cbv(i < desc.constantBuffers.size() ? desc.constantBuffers[i] : nullptr));
    list->SetComputeRootConstantBufferView(UINT(L.engineConstants), cbv(g.engineConstants));
    list->SetComputeRootConstantBufferView(UINT(L.lightConstants),  cbv(g.lightConstants));
    if (L.resourceTable >= 0) list->SetComputeRootDescriptorTable(UINT(L.resourceTable), resourceTable);
    if (L.samplerTable  >= 0) list->SetComputeRootDescriptorTable(UINT(L.samplerTable),  samplerTable);
    list->SetComputeRootDescriptorTable(UINT(L.globalsTable), globalsTable);
    list->SetComputeRootDescriptorTable(UINT(L.bufferTable),  bufferTable);
    list->SetComputeRootDescriptorTable(UINT(L.textureTable), textureTable);
    // State object занимает слот конвейера списка - следующая отрисовка ставит свой PSO сама.
    list->SetPipelineState1(p->StateObject());
    const D3D12_DISPATCH_RAYS_DESC rays = p->DispatchDesc(desc.rayGeneration, desc.width, desc.height, desc.depth);
    list->DispatchRays(&rays);

    // Запись в UAV видна следующим запускам (накопление кадров) и сборкам.
    D3D12_RESOURCE_BARRIER b{};
    b.Type          = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource = nullptr;
    list->ResourceBarrier(1, &b);
}

} // namespace Fire2D::RHI::D3D12
