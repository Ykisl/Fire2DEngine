#pragma once

#include "D3D12Common.h"

#include "Fire2D/RHI/IAccelerationStructure.h"
#include "Fire2D/RHI/RayTracingTypes.h"

#include <span>

namespace Fire2D::RHI::D3D12 {

class D3D12Device;

// Ускоряющая структура DXR: буфер результата (всегда в состоянии
// RAYTRACING_ACCELERATION_STRUCTURE) + scratch для сборки. BLAS строится один
// раз (scratch отпускается после кадра), TLAS - каждым BuildTop (scratch и
// результат живут с объектом, растут по числу экземпляров). Сборка пишется в
// список команд кадра с UAV-барьерами до (чтение прошлым DispatchRays) и после.
class D3D12AccelerationStructure final : public IAccelerationStructure {
public:
    D3D12AccelerationStructure(D3D12Device& device, AccelerationStructureLevel level, uint32_t flags,
                               uint32_t capacity);
    ~D3D12AccelerationStructure() override;

    AccelerationStructureLevel Level()        const override { return m_Level; }
    uint64_t                   SizeInBytes()  const override { return m_ResultSize; }
    uint32_t                   ElementCount() const override { return m_Count; }

    bool BuildBottom(std::span<const RayTracingGeometryDesc> geometries);
    bool BuildTop(std::span<const RayTracingInstance> instances);

    bool                      Built()   const { return m_Built; }
    D3D12_GPU_VIRTUAL_ADDRESS Address() const;

private:
    // Буфер результата не меньше resultSize (старый - отложенно), scratch - не меньше scratchSize.
    bool Reserve(uint64_t resultSize, uint64_t scratchSize);
    void UavBarrier();

    D3D12Device&               m_Device;
    AccelerationStructureLevel m_Level;
    uint32_t                   m_Flags;
    uint32_t                   m_Capacity;     // TLAS: экземпляров, под которые выделены буферы
    uint32_t                   m_Count = 0;
    bool                       m_Built = false;
    ComPtr<ID3D12Resource>     m_Result;
    ComPtr<ID3D12Resource>     m_Scratch;
    uint64_t                   m_ResultSize  = 0;
    uint64_t                   m_ScratchSize = 0;
};

} // namespace Fire2D::RHI::D3D12
