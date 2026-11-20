#pragma once

#include "D3D12Texture.h"

#include "Fire2D/RHI/IRenderTarget.h"

#include <memory>

namespace Fire2D::RHI::D3D12 {

class D3D12Device;

// Render target: цвет (текстура для сэмплинга; при MSAA - отдельный
// multisample-ресурс + резолв в эту текстуру) и глубина/трафарет D24S8
// (своя, текстурой при depthAsTexture, или заимствованная у другого RT).
class D3D12RenderTarget final : public IRenderTarget {
public:
    D3D12RenderTarget(D3D12Device& device, uint32_t width, uint32_t height, uint32_t samples);
    ~D3D12RenderTarget() override;

    uint32_t  Width()       const override { return m_Width; }
    uint32_t  Height()      const override { return m_Height; }
    uint32_t  SampleCount() const override { return m_Samples; }
    ITexture* ColorTexture() const override { return m_Color.get(); }
    ITexture* DepthTexture() const override { return m_DepthTexture.get(); }

    // Сборка (D3D12Device::CreateRenderTarget).
    std::unique_ptr<D3D12Texture> m_Color;          // nullptr - только глубина
    TrackedResource               m_MsaaColor;      // при SampleCount > 1
    D3D12_CPU_DESCRIPTOR_HANDLE   m_Rtv{};
    DXGI_FORMAT                   m_ColorFormat = DXGI_FORMAT_UNKNOWN;
    std::unique_ptr<D3D12Texture> m_DepthTexture;   // своя глубина, сэмплируемая (depthAsTexture)
    TrackedResource               m_DepthResource;  // своя глубина, только таргет (в т.ч. MSAA)
    D3D12_CPU_DESCRIPTOR_HANDLE   m_Dsv{};
    D3D12RenderTarget*            m_SharedDepth = nullptr;   // глубина другого RT

    // Что рисуется (для устройства).
    TrackedResource*            ColorTarget();
    TrackedResource*            DepthTarget();
    D3D12_CPU_DESCRIPTOR_HANDLE DepthView() const;
    bool                        HasDepth() const { return m_DepthTexture || m_DepthResource.resource || m_SharedDepth; }

private:
    D3D12Device& m_Device;
    uint32_t     m_Width, m_Height, m_Samples;
};

} // namespace Fire2D::RHI::D3D12
