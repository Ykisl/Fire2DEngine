#include "Fire2D/Graphics/PostProcess/PostProcessContext.h"

#include "Fire2D/Graphics/PostProcess/PostBlitter.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"

namespace Fire2D::Graphics {

void PostProcessContext::Blit(const std::shared_ptr<Texture>& src,
                              RenderTexture& dst, Material& mat) {
    if (m_Blitter) m_Blitter->Blit(src, dst, mat, m_Mask);
}

void PostProcessContext::BlitThrough(Material& mat) {
    if (m_Blitter && m_Dest) m_Blitter->Blit(m_Source, *m_Dest, mat, m_Mask);
}

std::shared_ptr<RenderTexture> PostProcessContext::AcquireTemp(
    uint32_t w, uint32_t h, RHI::PixelFormat fmt, uint32_t samples) {
    return m_Stack ? m_Stack->AcquireTemp(w, h, fmt, samples) : nullptr;
}

} // namespace Fire2D::Graphics
