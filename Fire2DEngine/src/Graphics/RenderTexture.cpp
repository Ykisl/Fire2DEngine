#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D::Graphics {

std::shared_ptr<RenderTexture> RenderTexture::Create(
    uint32_t width, uint32_t height,
    const RenderTextureOptions& opts)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("RenderTexture::Create: no active render device");
        return nullptr;
    }

    RHI::RenderTargetDesc desc{};
    desc.width       = width;
    desc.height      = height;
    desc.colorFormat = opts.colorFormat;
    desc.hasDepth    = opts.hasDepth;
    desc.hasStencil  = opts.hasStencil;
    desc.sampleCount = opts.sampleCount;
    desc.filter      = opts.filter;
    desc.wrap        = opts.wrap;
    desc.debugName   = opts.debugName;

    auto target = device->CreateRenderTarget(desc);
    if (!target) {
        FIRE2D_ERROR("RenderTexture::Create: device->CreateRenderTarget failed");
        return nullptr;
    }

    auto rt = std::shared_ptr<RenderTexture>(new RenderTexture());
    rt->m_Width  = width;
    rt->m_Height = height;
    rt->m_Target = std::move(target);
    return rt;
}

std::shared_ptr<RenderTexture> RenderTexture::Adopt(
    std::unique_ptr<RHI::IRenderTarget> target, uint32_t width, uint32_t height)
{
    if (!target) return nullptr;
    auto rt = std::shared_ptr<RenderTexture>(new RenderTexture());
    rt->m_Width  = width;
    rt->m_Height = height;
    rt->m_Target = std::move(target);
    return rt;
}

std::shared_ptr<Texture> RenderTexture::AsTexture() const {
    if (!m_Target) return nullptr;
    // Anchor = shared_ptr на этот RT (через shared_from_this). Он живёт В
    // ВОЗВРАЩАЕМОМ view (у вызывающего), а НЕ внутри RT - поэтому цикла нет:
    // когда и внешние RT-ссылки, и view отпущены, RT освобождается (→
    // ~GLES3RenderTarget → glDeleteFramebuffers). View безопасно переживает
    // внешние RT-ссылки (не UAF). RT всегда владеется shared_ptr (ctor private,
    // Create - единственный путь), поэтому shared_from_this валиден.
    return Texture::FromBorrowedHandle(
        m_Target->ColorTexture(),
        const_cast<RenderTexture*>(this)->shared_from_this());
}

void RenderTexture::Resolve() {
    if (!m_Target) return;
    if (auto* dev = CurrentDevice()) {
        dev->ResolveRenderTarget(m_Target.get());
    }
}

RenderTexture::~RenderTexture() = default;

} // namespace Fire2D::Graphics
