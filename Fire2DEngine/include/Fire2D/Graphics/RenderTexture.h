#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderTarget.h"

#include <memory>
#include <string_view>

namespace Fire2D::Graphics {

struct RenderTextureOptions {
    RHI::PixelFormat   colorFormat = RHI::PixelFormat::RGBA8;
    bool               hasDepth    = false;
    bool               hasStencil  = false;
    // 1 = без anti-aliasing. 2/4/8 = MSAA. После окончания отрисовки в RT
    // нужно вызвать Resolve() перед использованием AsTexture в шейдере.
    uint32_t           sampleCount = 1;
    RHI::TextureFilter filter      = RHI::TextureFilter::Linear;
    RHI::TextureWrap   wrap        = RHI::TextureWrap::ClampToEdge;
    std::string_view   debugName;
};

// Высокоуровневая обёртка над RHI::IRenderTarget. Можно отдавать в
// IRenderDevice::BindRenderTarget(rt->Handle()), а color attachment забирать
// как Graphics::Texture для sampling в шейдере (material->SetTexture).
class FIRE2D_EXPORT RenderTexture {
public:
    static std::shared_ptr<RenderTexture> Create(
        uint32_t width, uint32_t height,
        const RenderTextureOptions& opts = {});

    RHI::IRenderTarget* Handle()      const { return m_Target.get(); }
    uint32_t             Width()      const { return m_Width; }
    uint32_t             Height()     const { return m_Height; }
    uint32_t             SampleCount() const { return m_Target ? m_Target->SampleCount() : 1; }

    // Для MSAA RT — резолвит multisample color в обычную texture (которую
    // отдаёт AsTexture). Для не-MSAA — no-op. Вызывать после draw'ов в RT,
    // перед использованием AsTexture как input в шейдере.
    void Resolve();

    // Color attachment в виде Graphics::Texture — отдавай в Material::SetTexture.
    // Этот текстурный wrapper лёгкий: не владеет ITexture (он живёт внутри RT),
    // но удобен для существующего API SetTexture / SamplerBinding.
    std::shared_ptr<Texture> AsTexture() const { return m_View; }

    ~RenderTexture();

private:
    RenderTexture() = default;

    std::unique_ptr<RHI::IRenderTarget> m_Target;
    std::shared_ptr<Texture>            m_View;     // view над m_Target->ColorTexture()
    uint32_t                            m_Width  = 0;
    uint32_t                            m_Height = 0;
};

} // namespace Fire2D::Graphics
