#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Image/PngEncode.h"
#include "Fire2D/IO/Image/PngDecode.h"   // IO::FlipPixelsY

#include <fstream>
#include <string>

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
    desc.hasDepth       = opts.hasDepth;
    desc.hasStencil     = opts.hasStencil;
    desc.depthAsTexture = opts.depthAsTexture;
    desc.depthCompare   = opts.depthCompare;
    desc.sampleCount = opts.sampleCount;
    desc.filter      = opts.filter;
    desc.wrap        = opts.wrap;
    desc.randomWrite = opts.randomWrite;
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

std::shared_ptr<Texture> RenderTexture::DepthAsTexture() const {
    if (!m_Target || !m_Target->DepthTexture()) return nullptr;
    // Тот же anchor-через-shared_from_this контракт, что и AsTexture (см. выше).
    return Texture::FromBorrowedHandle(
        m_Target->DepthTexture(),
        const_cast<RenderTexture*>(this)->shared_from_this());
}

std::shared_ptr<RenderTexture> RenderTexture::CreateForCamera(
    uint32_t width, uint32_t height, RHI::PixelFormat color, uint32_t samples)
{
    RenderTextureOptions o;
    o.colorFormat = color;
    o.hasDepth    = true;   // камера пишет depth (opaque-проход) - обязателен
    if (samples > 1 && CurrentDevice() &&
        CurrentDevice()->IsFeatureSupported(RHI::DeviceFeature::MultisampleRenderTargets)) {
        o.sampleCount = samples;
        if (auto rt = Create(width, height, o)) return rt;
        o.sampleCount = 1;
    }
    return Create(width, height, o);
}

void RenderTexture::Resolve() {
    if (!m_Target) return;
    if (auto* dev = CurrentDevice()) {
        dev->ResolveRenderTarget(m_Target.get());
    }
}

PixelReadback RenderTexture::ReadPixels() const {
    return ReadPixels(0, 0, m_Width, m_Height);
}

PixelReadback RenderTexture::ReadPixels(uint32_t x, uint32_t y,
                                        uint32_t w, uint32_t h) const {
    PixelReadback r;
    if (!m_Target || w == 0 || h == 0) return r;
    auto* dev = CurrentDevice();
    if (!dev) return r;
    // MSAA: резолв перед чтением (ReadPixelsFromTarget читает резолв-буфер).
    if (SampleCount() > 1) const_cast<RenderTexture*>(this)->Resolve();

    // x,y - top-left origin (engine-convention). На GL readback bottom-left,
    // поэтому конвертируем Y и потом флипаем строки в top-down. На top-left
    // backend'е (IsYFlipped()==false) ни конверсии, ни flip'а.
    const bool yflip = dev->IsYFlipped();
    const uint32_t readY = yflip ? (m_Height >= y + h ? m_Height - y - h : 0) : y;

    r.pixels.resize(static_cast<std::size_t>(w) * h * 4);
    if (!dev->ReadPixelsFromTarget(m_Target.get(), x, readY, w, h, r.pixels.data())) {
        r.pixels.clear();
        return r;   // ok=false (float-RT / no-readback backend)
    }
    if (yflip) IO::FlipPixelsY(r.pixels.data(), w, h, 4);
    r.width = w; r.height = h; r.ok = true;
    return r;
}

bool RenderTexture::SavePNG(std::string_view path) const {
    const PixelReadback r = ReadPixels();
    if (!r.ok) return false;
    const std::vector<uint8_t> png = IO::EncodePng(r.pixels.data(), r.width, r.height, 4);
    if (png.empty()) return false;
    std::ofstream f(std::string(path), std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()),
            static_cast<std::streamsize>(png.size()));
    return f.good();
}

RenderTexture::~RenderTexture() = default;

} // namespace Fire2D::Graphics
