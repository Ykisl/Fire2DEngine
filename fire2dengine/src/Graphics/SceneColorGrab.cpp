#include "Fire2D/Graphics/SceneColorGrab.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

SceneColorGrab::SceneColorGrab()  = default;
SceneColorGrab::~SceneColorGrab() = default;

void SceneColorGrab::Invalidate() {
    m_GrabRT.reset();
    m_W = m_H = 0;
}

std::shared_ptr<Texture> SceneColorGrab::Grab(RHI::IRenderTarget* sceneRT,
                                              uint32_t w, uint32_t h,
                                              RHI::PixelFormat fmt) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !sceneRT || w == 0 || h == 0) return nullptr;

    // (Пере)создаём pooled color-only RT при первом вызове / смене размера/формата.
    if (!m_GrabRT || m_W != w || m_H != h || m_Fmt != fmt) {
        RenderTextureOptions opts;
        opts.colorFormat = fmt;
        opts.hasDepth    = false;   // depth не нужен - остаётся у scene-RT
        opts.hasStencil  = false;
        opts.filter      = RHI::TextureFilter::Linear;
        opts.wrap        = RHI::TextureWrap::ClampToEdge;  // offset-сэмпл у краёв clamp'ится
        opts.debugName   = "SceneColorGrab";
        m_GrabRT = RenderTexture::Create(w, h, opts);
        m_W = w; m_H = h; m_Fmt = fmt;
    }
    if (!m_GrabRT) return nullptr;

    device->BlitColor(sceneRT, m_GrabRT->Handle());
    device->BindRenderTarget(sceneRT);   // вернуть scene-RT активным для Pass2
    return m_GrabRT->AsTexture();
}

} // namespace Fire2D::Graphics
