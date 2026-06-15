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
    PixelFormat    colorFormat = PixelFormat::RGBA8;
    bool           hasDepth    = false;     // 24-bit depth renderbuffer
    bool           hasStencil  = false;     // 8-bit (если hasDepth - depth24-stencil8)
    // 1 = без MSAA (color → текстура напрямую).
    // 2/4/8 = MSAA renderbuffer; перед sampling требуется Resolve() через
    // BlitRenderTarget - color blittится в обычную texture.
    uint32_t       sampleCount = 1;
    TextureFilter  filter      = TextureFilter::Linear;  // для последующего sampling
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
    virtual ITexture* ColorTexture() const = 0;

    // Backend-непрозрачный handle depth/stencil буфера (GL renderbuffer id и
    // т.п.). Нужен CreateRenderTargetSharingDepthStencil чтобы прикрепить тот
    // же буфер к другому FBO. 0 = у RT нет depth/stencil. Default 0 - backend'ы
    // без shared-RT поддержки безопасны.
    virtual uintptr_t SharedDepthStencilHandle() const { return 0; }
};

} // namespace Fire2D::RHI
