#pragma once

#include "D3D12TrackedResource.h"

#include "Fire2D/RHI/BufferTypes.h"
#include "Fire2D/RHI/IBuffer.h"

#include <vector>

namespace Fire2D::RHI::D3D12 {

class D3D12Device;

// Буфер. Uniform и Dynamic/Stream - "переименование": данные живут в копии на
// CPU, перед отрисовкой, если менялись (или кадр сменился), копируются в
// кольцо загрузки - у каждой отрисовки свой срез, как glBufferSubData в GL.
// Static - ресурс в видеопамяти; Update пишет копирование в список команд
// (порядок с отрисовками сохраняется).
class D3D12Buffer final : public IBuffer {
public:
    D3D12Buffer(D3D12Device& device, const BufferDesc& desc);
    ~D3D12Buffer() override;

    BufferUsage Usage() const override { return m_Usage; }
    size_t      Size()  const override { return m_Size; }
    void Update(const void* data, size_t size, size_t offset) override;

    bool Valid() const { return m_Dynamic || m_Static.resource; }
    // GPU-адрес актуальных данных (динамический - загружает при необходимости).
    D3D12_GPU_VIRTUAL_ADDRESS Address();
    // Сколько байт видно вершинному/индексному view.
    uint32_t ViewSize() const;

private:
    void UploadStatic(const void* data, size_t size, size_t offset);

    D3D12Device&              m_Device;
    BufferUsage               m_Usage;
    size_t                    m_Size;
    bool                      m_Dynamic;
    std::vector<uint8_t>      m_Shadow;          // динамический: данные на CPU
    size_t                    m_Extent  = 0;     // динамический: сколько байт когда-либо записано
    bool                      m_Dirty   = true;
    uint64_t                  m_Serial  = 0;     // кадр, в кольце которого лежит m_Address
    D3D12_GPU_VIRTUAL_ADDRESS m_Address = 0;
    TrackedResource           m_Static;
    D3D12_RESOURCE_STATES     m_ReadState = D3D12_RESOURCE_STATE_GENERIC_READ;
};

} // namespace Fire2D::RHI::D3D12
