#include "Fire2D/Graphics/DepthGrab.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

DepthGrab::DepthGrab()  = default;
DepthGrab::~DepthGrab() = default;

void DepthGrab::Invalidate() {
    m_GrabRT.reset();
    m_W = m_H = 0;
}

std::shared_ptr<Texture> DepthGrab::Grab(RHI::IRenderTarget* sceneRT,
                                         uint32_t w, uint32_t h) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !sceneRT || w == 0 || h == 0) return nullptr;

    // (Пере)создаём pooled colorless depth-texture RT при первом вызове / resize.
    if (!m_GrabRT || m_W != w || m_H != h) {
        RenderTextureOptions opts;
        opts.colorFormat    = RHI::PixelFormat::Unknown;  // colorless (depth-only)
        opts.hasDepth       = true;
        opts.depthAsTexture = true;                        // sampleable Depth24Stencil8
        opts.filter         = RHI::TextureFilter::Nearest; // depth - point-sample
        opts.wrap           = RHI::TextureWrap::ClampToEdge;
        opts.debugName      = "CameraDepthGrab";
        m_GrabRT = RenderTexture::Create(w, h, opts);
        m_W = w; m_H = h;
    }
    if (!m_GrabRT) return nullptr;

    device->BlitDepth(sceneRT, m_GrabRT->Handle());
    device->BindRenderTarget(sceneRT);   // вернуть scene-RT активным для Pass2
    return m_GrabRT->DepthAsTexture();
}

} // namespace Fire2D::Graphics
