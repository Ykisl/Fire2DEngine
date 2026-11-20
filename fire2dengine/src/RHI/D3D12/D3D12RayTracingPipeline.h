#pragma once

#include "D3D12Common.h"
#include "D3D12TrackedResource.h"

#include "Fire2D/RHI/IRayTracingPipeline.h"
#include "Fire2D/RHI/RayTracingPipelineDesc.h"

namespace Fire2D::RHI::D3D12 {

class D3D12Device;

// Конвейер DXR: state object (DXIL-библиотека + hit-группы + конфиги +
// глобальная корневая сигнатура) и таблица шейдеров в видеопамяти. Локальных
// корневых аргументов нет - запись таблицы = идентификатор шейдера (32 байта).
//
// Таблица: raygen-записи по 64 байта (начало каждой - выравнивание таблицы),
// затем miss-таблица и таблица hit-групп с шагом 32 байта.
class D3D12RayTracingPipeline final : public IRayTracingPipeline {
public:
    // Индексы корневых параметров (-1 - параметра нет).
    struct RootLayout {
        uint32_t constantBuffers = 0;    // b0..b(n-1) space0 - параметры 0..n-1
        int      engineConstants = -1;   // b0 space1
        int      lightConstants  = -1;   // b1 space1
        int      resourceTable   = -1;   // t space0 + u space0
        int      samplerTable    = -1;   // s space0
        int      globalsTable    = -1;   // t0..t3 space1
        int      bufferTable     = -1;   // space2
        int      textureTable    = -1;   // space3
        uint32_t shaderResources  = 0;
        uint32_t storageResources = 0;
        uint32_t samplers         = 0;
    };

    D3D12RayTracingPipeline(D3D12Device& device, const RayTracingPipelineDesc& desc);
    ~D3D12RayTracingPipeline() override;

    uint32_t RayGenerationCount() const override { return m_RayGenCount; }
    uint32_t MissCount()          const override { return m_MissCount; }
    uint32_t HitGroupCount()      const override { return m_HitGroupCount; }

    bool                 Valid() const { return m_StateObject && m_Table.resource; }
    ID3D12StateObject*   StateObject()   const { return m_StateObject.Get(); }
    ID3D12RootSignature* RootSignature() const { return m_RootSignature.Get(); }
    const RootLayout&    Layout()        const { return m_Layout; }
    // Таблица шейдеров - в NON_PIXEL_SHADER_RESOURCE (переход при первом запуске).
    TrackedResource&     Table() { return m_Table; }
    D3D12_DISPATCH_RAYS_DESC DispatchDesc(uint32_t rayGeneration, uint32_t width, uint32_t height,
                                          uint32_t depth) const;

private:
    bool CreateRootSignature(const RayTracingPipelineDesc& desc);
    bool CreateStateObject(const RayTracingPipelineDesc& desc);
    bool CreateShaderTable(const RayTracingPipelineDesc& desc);

    D3D12Device&                m_Device;
    ComPtr<ID3D12RootSignature> m_RootSignature;
    ComPtr<ID3D12StateObject>   m_StateObject;
    TrackedResource             m_Table;
    RootLayout                  m_Layout;
    uint32_t m_RayGenCount = 0, m_MissCount = 0, m_HitGroupCount = 0;
    uint64_t m_MissOffset = 0, m_HitGroupOffset = 0, m_TableSize = 0;
};

} // namespace Fire2D::RHI::D3D12
