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

    // Lifetime anchor — сам shared_ptr<RenderTexture>. Texture-view удерживает
    // anchor, продлевая жизнь RT-объекта пока view используется в Material.
    // SAFE: при разрушении last RenderTexture-shared_ptr — анчор тоже умрёт,
    // но он у нас self-shared, поэтому используем shared_from_this-эквивалент.
    std::shared_ptr<RenderTexture> anchor = rt;
    rt->m_View = Texture::FromBorrowedHandle(rt->m_Target->ColorTexture(),
                                              std::move(anchor));
    return rt;
}

void RenderTexture::Resolve() {
    if (!m_Target) return;
    if (auto* dev = CurrentDevice()) {
        dev->ResolveRenderTarget(m_Target.get());
    }
}

RenderTexture::~RenderTexture() = default;

} // namespace Fire2D::Graphics
