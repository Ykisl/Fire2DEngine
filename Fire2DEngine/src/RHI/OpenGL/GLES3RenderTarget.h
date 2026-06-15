#pragma once

#include "Fire2D/RHI/IRenderTarget.h"
#include "RHI/OpenGL/GLHeaders.h"

#include <memory>

namespace Fire2D::RHI {

class ITexture;

// Внутри держит до двух FBO:
//   • m_FBO        - основной (target для draw'ов). Если MSAA - multisample
//                    renderbuffer'ы; иначе color texture напрямую.
//   • m_ResolveFBO - только при MSAA - обычный FBO с одной color-texture,
//                    куда blit'им результат через ResolveRenderTarget.
class GLES3RenderTarget final : public IRenderTarget {
public:
    // ownsDepthRb=false: m_DepthRb заимствован у другого RT (shared depth/
    // stencil, см. CreateRenderTargetSharingDepthStencil) - деструктор его НЕ
    // удаляет, иначе dangling/double-free у владельца.
    GLES3RenderTarget(GLuint fbo, GLuint resolveFbo,
                      GLuint colorRb, GLuint depthRb,
                      std::unique_ptr<ITexture> color,
                      uint32_t width, uint32_t height, uint32_t samples,
                      bool ownsDepthRb = true)
        : m_FBO(fbo), m_ResolveFBO(resolveFbo),
          m_ColorRb(colorRb), m_DepthRb(depthRb),
          m_Color(std::move(color)),
          m_Width(width), m_Height(height), m_Samples(samples),
          m_OwnsDepthRb(ownsDepthRb) {}

    ~GLES3RenderTarget() override;

    uint32_t  Width()       const override { return m_Width; }
    uint32_t  Height()      const override { return m_Height; }
    uint32_t  SampleCount() const override { return m_Samples; }
    ITexture* ColorTexture() const override { return m_Color.get(); }
    uintptr_t SharedDepthStencilHandle() const override { return m_DepthRb; }

    GLuint Handle()         const { return m_FBO; }
    GLuint ResolveHandle()  const { return m_ResolveFBO; } // 0 = no MSAA

private:
    GLuint   m_FBO        = 0;
    GLuint   m_ResolveFBO = 0;       // 0 для single-sample RT
    GLuint   m_ColorRb    = 0;       // multisample color renderbuffer (только MSAA)
    GLuint   m_DepthRb    = 0;       // depth/stencil renderbuffer
    std::unique_ptr<ITexture> m_Color;
    uint32_t m_Width   = 0;
    uint32_t m_Height  = 0;
    uint32_t m_Samples = 1;
    bool     m_OwnsDepthRb = true;   // false = заимствован (shared), не удалять
};

} // namespace Fire2D::RHI
