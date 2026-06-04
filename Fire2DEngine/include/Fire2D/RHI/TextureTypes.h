#pragma once

#include <cstdint>
#include <string_view>

namespace Fire2D::RHI {

enum class PixelFormat : uint8_t {
    Unknown = 0,
    R8,       // 1-канальный 8-bit (font atlases, маски)
    RG8,      // 2-канальный 8-bit
    RGB8,     // 3-канальный 8-bit (JPEG-like)
    RGBA8,    // 4-канальный 8-bit (самый частый)
    RGBA16F,  // 4-канальный half-float (HDR)
    RGBA32F,  // 4-канальный full-float (данные, HDR)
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
    const void*   initialData = nullptr; // nullptr = пустая/render target
    std::string_view debugName;
};

} // namespace Fire2D::RHI
