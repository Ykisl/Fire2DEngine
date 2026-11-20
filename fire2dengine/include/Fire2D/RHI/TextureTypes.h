#pragma once

#include <cstdint>
#include <string_view>

namespace Fire2D::RHI {

enum class PixelFormat : uint8_t {
    Unknown = 0,
    R8,       // 1-канальный 8-bit (font atlases, маски)
    RG8,      // 2-канальный 8-bit
    RGB8,     // 3-канальный 8-bit (JPEG-like)
    RGBA8,    // 4-канальный 8-bit (самый частый), данные в linear space
    RGBA8_SRGB, // 4-канальный 8-bit, данные в sRGB (GPU линеаризует на сэмпле)
    RGBA16F,  // 4-канальный half-float (HDR)
    RGBA32F,  // 4-канальный full-float (данные, HDR)
    Depth24Stencil8, // sampleable depth(24)+stencil(8) текстура; сэмпл -> .r = depth [0,1]
                     // (Unity _CameraDepthTexture). COMPARE_MODE=NONE (не shadow).
};

enum class TextureFilter : uint8_t {
    Nearest, // pixel-art
    Linear,  // сглаживание (по умолчанию)
};

enum class TextureWrap : uint8_t {
    Repeat,
    ClampToEdge,
    MirroredRepeat,
};

struct TextureDesc {
    uint32_t      width  = 0;
    uint32_t      height = 0;
    PixelFormat   format = PixelFormat::RGBA8;
    TextureFilter minFilter = TextureFilter::Linear;
    TextureFilter magFilter = TextureFilter::Linear;
    TextureWrap   wrapU = TextureWrap::ClampToEdge;
    TextureWrap   wrapV = TextureWrap::ClampToEdge;
    bool          generateMipmaps = false;
    const void*   initialData = nullptr; // mip 0 (или nullptr для empty/RT)

    // Pre-baked mipchain (offline-bake). Когда mipDataCount > 1 - RHI
    // заливает каждый уровень из mipData[i] (mip 0 = mipData[0], mip 1 =
    // (width/2)x(height/2), и т.д.). При mipDataCount > 1 поля initialData
    // и generateMipmaps игнорируются. Для default-поведения (один mip)
    // оставь mipDataCount = 0.
    const void* const* mipData      = nullptr;
    uint32_t           mipDataCount = 0;

    // Запись из шейдеров (RWTexture2D, Unity RenderTexture.enableRandomWrite):
    // выход трассировки лучей. Форматы: R8, RGBA8, RGBA16F, RGBA32F (sRGB -
    // нельзя). GL флаг игнорирует.
    bool               randomWrite  = false;

    std::string_view debugName;
};

} // namespace Fire2D::RHI
