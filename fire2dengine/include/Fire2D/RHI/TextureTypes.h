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
    // Блочное сжатие (блок 4x4 = 16 байт): данные заливаются как есть, строки
    // блоков - в соглашении бэкенда (IsYFlipped: GL снизу вверх). Доступность -
    // SupportsTextureFormat (D3D12 - всегда, GL - BPTC-расширение).
    BC7,        // RGBA8 UNORM, данные linear
    BC7_SRGB,   // RGBA8 UNORM, данные sRGB (GPU линеаризует на сэмпле)
    BC6H,       // RGB half float без знака (HDR), альфа = 1
};

// Блочно сжатый формат (BC7 / BC6H): уровень - блоки 4x4 по 16 байт.
inline bool IsBlockCompressed(PixelFormat f) {
    return f == PixelFormat::BC7 || f == PixelFormat::BC7_SRGB || f == PixelFormat::BC6H;
}

// Байт на уровень width x height сжатого формата (блоки, края - целым блоком).
inline uint32_t BlockCompressedBytes(uint32_t width, uint32_t height) {
    return ((width + 3) / 4) * ((height + 3) / 4) * 16;
}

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
    // With both data pointers null, mipDataCount reserves uninitialized
    // levels for progressive RGBA16F uploads. Fill every level before use.
    const void* const* mipData      = nullptr;
    uint32_t           mipDataCount = 0;

    // Запись из шейдеров (RWTexture2D, Unity RenderTexture.enableRandomWrite):
    // выход трассировки лучей. Форматы: R8, RGBA8, RGBA16F, RGBA32F (sRGB -
    // нельзя). GL флаг игнорирует.
    bool               randomWrite  = false;

    std::string_view debugName;
};

} // namespace Fire2D::RHI
