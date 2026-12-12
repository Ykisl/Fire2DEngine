#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/ReadbackResult.h"
#include "Fire2D/RHI/IRenderTarget.h"

#include <memory>
#include <string_view>

namespace Fire2D::Graphics {

struct RenderTextureOptions {
    // PixelFormat::Unknown -> colorless (нет color attachment; напр. depth-only
    // grab). AsTexture() тогда null - бери DepthAsTexture().
    RHI::PixelFormat   colorFormat = RHI::PixelFormat::RGBA8;
    bool               hasDepth    = false;
    bool               hasStencil  = false;
    // depth/stencil как SAMPLEABLE текстура (Depth24Stencil8) -> DepthAsTexture().
    // Требует hasDepth, несовместимо с MSAA. См. RHI RenderTargetDesc.
    bool               depthAsTexture = false;
    // С depthAsTexture: глубина сэмплится со сравнением (карта теней,
    // SamplerComparisonState) - см. RHI RenderTargetDesc::depthCompare.
    bool               depthCompare   = false;
    // 1 = без anti-aliasing. 2/4/8 = MSAA. После окончания отрисовки в RT
    // нужно вызвать Resolve() перед использованием AsTexture в шейдере.
    uint32_t           sampleCount = 1;
    RHI::TextureFilter filter      = RHI::TextureFilter::Linear;
    RHI::TextureWrap   wrap        = RHI::TextureWrap::ClampToEdge;
    // Запись цвета из шейдеров трассировки лучей (RWTexture2D), Unity
    // RenderTexture.enableRandomWrite: выход RayTracingShader::Dispatch. Без MSAA,
    // формат - RGBA8 / RGBA16F / RGBA32F / R8 (не sRGB).
    bool               randomWrite = false;
    std::string_view   debugName;
};

// Высокоуровневая обёртка над RHI::IRenderTarget. Можно отдавать в
// IRenderDevice::BindRenderTarget(rt->Handle()), а color attachment забирать
// как Graphics::Texture для sampling в шейдере (material->SetTexture).
class FIRE2D_EXPORT RenderTexture : public std::enable_shared_from_this<RenderTexture> {
public:
    static std::shared_ptr<RenderTexture> Create(
        uint32_t width, uint32_t height,
        const RenderTextureOptions& opts = {});

    // Обернуть УЖЕ созданный RHI render target (напр. от
    // CreateRenderTargetSharingDepthStencil) в RenderTexture, чтобы пользоваться
    // AsTexture()/Resolve()/Handle(). RenderTexture становится владельцем target.
    static std::shared_ptr<RenderTexture> Adopt(
        std::unique_ptr<RHI::IRenderTarget> target,
        uint32_t width, uint32_t height);

    // Удобный конструктор для Camera.targetTexture: hasDepth=true по умолчанию
    // (3D/opaque-камера пишет depth - без depth-буфера z-test молча no-op,
    // тихий z-fighting footgun). Unity ~ new RenderTexture(w, h, 24).
    static std::shared_ptr<RenderTexture> CreateForCamera(
        uint32_t width, uint32_t height,
        RHI::PixelFormat color = RHI::PixelFormat::RGBA8, uint32_t samples = 1);

    RHI::IRenderTarget* Handle()      const { return m_Target.get(); }
    uint32_t             Width()      const { return m_Width; }
    uint32_t             Height()     const { return m_Height; }
    uint32_t             SampleCount() const { return m_Target ? m_Target->SampleCount() : 1; }

    // Для MSAA RT - резолвит multisample color в обычную texture (которую
    // отдаёт AsTexture). Для не-MSAA - no-op. Вызывать после draw'ов в RT,
    // перед использованием AsTexture как input в шейдере.
    void Resolve();

    // Color attachment в виде Graphics::Texture - отдавай в Material::SetTexture.
    // Строится ЛЕНИВО на каждый вызов: view держит shared_ptr на сам RT (через
    // shared_from_this), продлевая его жизнь пока используется в Material. View
    // НЕ хранится внутри RT → нет self-cycle (иначе RT никогда не освобождался
    // бы - утечка FBO/текстур на каждое пересоздание, напр. resize).
    std::shared_ptr<Texture> AsTexture() const;

    // Sampleable depth/stencil attachment как Graphics::Texture (только если RT
    // создан с depthAsTexture). null иначе. Сэмпл даёт raw depth в .r (Unity
    // _CameraDepthTexture) - линеаризуй LinearEyeDepth/Linear01Depth в шейдере.
    // Тот же anchor-lifetime контракт, что у AsTexture (view держит RT живым).
    std::shared_ptr<Texture> DepthAsTexture() const;

    // --- CPU readback (project-callable; движок сам НЕ вызывает) -------------
    // Синхронно читает цвет RT в RGBA8 top-down PixelReadback. Для MSAA авто-
    // Resolve'ит. Main-thread / GL-context only; НЕ звать во время активного
    // render-pass'а (биндит/восстанавливает FBO + стопорит GPU). float-RT
    // (RGBA16F/32F) → ok=false (см. ReadPixelsFromTarget). Аналог Unity
    // Texture2D.ReadPixels, но источник - явный RT, без global active-RT.
    PixelReadback ReadPixels() const;                                          // весь RT
    PixelReadback ReadPixels(uint32_t x, uint32_t y, uint32_t w, uint32_t h) const; // top-left sub-rect

    // ReadPixels -> IO::EncodePng -> файл. true при успехе. Скриншот того, что
    // ТЫ отрисовал в RT (НЕ презентованного кадра - для него
    // Application::CaptureBackbuffer).
    bool SavePNG(std::string_view path) const;

    ~RenderTexture();

private:
    RenderTexture() = default;

    std::unique_ptr<RHI::IRenderTarget> m_Target;
    uint32_t                            m_Width  = 0;
    uint32_t                            m_Height = 0;
};

} // namespace Fire2D::Graphics
