#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/ITexture.h"
#include "Fire2D/RHI/TextureTypes.h"

#include <cstdint>
#include <string_view>

namespace Fire2D::RHI {

// Описание off-screen render target'а. Минимальный набор для 2D / простого
// post-processing: один color attachment + опциональный depth/stencil.
struct RenderTargetDesc {
    uint32_t       width  = 0;
    uint32_t       height = 0;
    // PixelFormat::Unknown -> color attachment'а НЕТ (colorless target, напр.
    // depth-only grab). drawbuffer/readbuffer выставляются в NONE.
    PixelFormat    colorFormat = PixelFormat::RGBA8;
    bool           hasDepth    = false;     // 24-bit depth renderbuffer
    bool           hasStencil  = false;     // 8-bit (если hasDepth - depth24-stencil8)
    // depthAsTexture: depth/stencil-аттачмент - SAMPLEABLE текстура
    // (Depth24Stencil8) вместо renderbuffer'а, доступна через DepthTexture()
    // для сэмпла в шейдере (Unity _CameraDepthTexture). Требует hasDepth.
    // Несовместимо с MSAA (sampleCount>1). Backend без поддержки -> depth RB.
    bool           depthAsTexture = false;
    // depthCompare (с depthAsTexture): глубина сэмплится СО СРАВНЕНИЕМ - карта
    // теней. В шейдере - SamplerComparisonState + SampleCmp(LevelZero): 1, если
    // опорная глубина <= сохранённой (LessEqual), с билинейной фильтрацией
    // результата (аппаратный PCF 2x2). GL - режим сравнения у текстуры
    // (sampler2DShadow), D3D12 - сравнивающий сэмплер.
    bool           depthCompare = false;
    // 1 = без MSAA (color → текстура напрямую).
    // 2/4/8 = MSAA renderbuffer; перед sampling требуется Resolve() через
    // BlitRenderTarget - color blittится в обычную texture.
    uint32_t       sampleCount = 1;
    TextureFilter  filter      = TextureFilter::Linear;  // для последующего sampling
    // Color-текстура пишется ещё и из шейдеров (RWTexture2D, Unity
    // RenderTexture.enableRandomWrite) - выход трассировки лучей. Не с MSAA и
    // не с sRGB-форматом. GL флаг игнорирует.
    bool           randomWrite = false;
    TextureWrap    wrap        = TextureWrap::ClampToEdge;
    std::string_view debugName;
};

// Render target - обёртка над framebuffer. Можно биндить в IRenderDevice
// как «активный» target для рисования и получать color attachment как
// обычную ITexture для sampling в шейдере.
class FIRE2D_EXPORT IRenderTarget {
public:
    virtual ~IRenderTarget() = default;

    virtual uint32_t Width()       const = 0;
    virtual uint32_t Height()      const = 0;
    virtual uint32_t SampleCount() const = 0;

    // Color attachment как обычная текстура - её можно отдать в Material
    // через SetTexture для последующего sampling. Для MSAA RT это resolve-
    // текстура; данные обновляются вызовом Resolve() в IRenderDevice.
    // nullptr для colorless target'а (RenderTargetDesc::colorFormat == Unknown).
    virtual ITexture* ColorTexture() const = 0;

    // Sampleable depth/stencil attachment как текстура (только если RT создан с
    // depthAsTexture). nullptr иначе (depth - renderbuffer / нет depth). Сэмпл
    // в шейдере даёт depth в .r. Используется DepthGrab -> _CameraDepthTexture.
    virtual ITexture* DepthTexture() const { return nullptr; }

    // Backend-непрозрачный handle depth/stencil буфера (GL renderbuffer id и
    // т.п.). Нужен CreateRenderTargetSharingDepthStencil чтобы прикрепить тот
    // же буфер к другому FBO. 0 = у RT нет depth/stencil. Default 0 - backend'ы
    // без shared-RT поддержки безопасны.
    virtual uintptr_t SharedDepthStencilHandle() const { return 0; }
};

} // namespace Fire2D::RHI
