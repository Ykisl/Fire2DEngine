#pragma once

#include "D3D12TrackedResource.h"

#include "Fire2D/RHI/ITexture.h"
#include "Fire2D/RHI/TextureTypes.h"

namespace Fire2D::RHI::D3D12 {

class D3D12Device;

// 2D-текстура: ресурс + SRV (вне шейдера, копируется в таблицу отрисовки) +
// ключ сэмплера (фильтры/адресация/мипы). Цвет и глубина render target'а -
// тоже D3D12Texture (RT берёт их ресурс как таргет, состояние общее).
class D3D12Texture final : public ITexture {
public:
    D3D12Texture(D3D12Device& device, TrackedResource resource, PixelFormat format,
                 uint32_t width, uint32_t height, uint32_t mipLevels, uint32_t samplerKey,
                 bool randomWrite = false);
    ~D3D12Texture() override;

    uint32_t    Width()  const override { return m_Width; }
    uint32_t    Height() const override { return m_Height; }
    PixelFormat Format() const override { return m_Format; }
    void Update(const void* data, uint32_t offsetX, uint32_t offsetY,
                uint32_t width, uint32_t height) override;
    uintptr_t NativeHandle() const override { return reinterpret_cast<uintptr_t>(m_Resource.resource.Get()); }

    TrackedResource&            Resource()   { return m_Resource; }
    D3D12_CPU_DESCRIPTOR_HANDLE Srv()  const { return m_Srv; }
    uint32_t                    SamplerKey() const { return m_SamplerKey; }
    uint32_t                    MipLevels()  const { return m_MipLevels; }
    bool                        RandomWrite() const { return m_RandomWrite; }
    // UAV (RWTexture2D, mip 0) в dest; false - текстура создана без randomWrite.
    bool WriteUav(D3D12_CPU_DESCRIPTOR_HANDLE dest) const;

    // Записать уровень mip (пиксели в формате ресурса, top-down) - копированием
    // в список команд. Ресурс остаётся в COPY_DEST; вызывающий потом переводит.
    bool UploadHalfRows(uint32_t mip, uint32_t first, uint32_t count, const void* pixels) override;
    bool UploadLevel(uint32_t mip, const void* pixels, uint32_t x, uint32_t y, uint32_t w, uint32_t h);

private:
    D3D12Device&                m_Device;
    TrackedResource             m_Resource;
    PixelFormat                 m_Format;
    uint32_t                    m_Width, m_Height, m_MipLevels;
    uint32_t                    m_SamplerKey;
    bool                        m_RandomWrite;
    D3D12_CPU_DESCRIPTOR_HANDLE m_Srv{};
};

} // namespace Fire2D::RHI::D3D12
