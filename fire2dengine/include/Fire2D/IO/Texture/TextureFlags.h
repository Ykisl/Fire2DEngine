#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Битовые флаги TextureHeader::flags.
//
// SRgb           - для RGBA8: данные в sRGB color space (RHI выберет
//                  GL_SRGB8_ALPHA8 при upload'е).
// PremulAlpha    - RGB-каналы уже умножены на alpha (rendering pass знает
//                  использовать соответствующий blend).
// FlipYBaked     - origin в нижнем-левом углу (mip 0 вертикально flip'нут
//                  при packing'е). Default = top-left как у stb_image.
enum class TextureFlags : uint16_t {
    None        = 0,
    SRgb        = 1u << 0,
    PremulAlpha = 1u << 1,
    FlipYBaked  = 1u << 2,
};

// Per-texture filter choice baked into TextureHeader::flags bits 3-4.
//
// Default  - header has NO opinion; runtime keeps TextureOptions.minFilter/magFilter
//            from caller. ALL EXISTING .ftex FILES (filterBits=0) decode as this -
//            backward-compatible sentinel.
// Nearest  - force RHI::TextureFilter::Nearest at runtime (pixel-art).
// Linear   - force RHI::TextureFilter::Linear at runtime.
// Reserved - future trilinear-explicit / aniso / etc.
inline constexpr uint16_t kTextureFilterShift = 3;
inline constexpr uint16_t kTextureFilterMask  = uint16_t(0x3) << kTextureFilterShift;

enum class TextureFilterChoice : uint16_t {
    Default  = 0,
    Nearest  = 1,
    Linear   = 2,
    Reserved = 3,
};

inline TextureFilterChoice ExtractFilter(uint16_t flags) {
    return static_cast<TextureFilterChoice>(
        (flags >> kTextureFilterShift) & uint16_t(0x3));
}
inline uint16_t EncodeFilter(TextureFilterChoice c) {
    return (static_cast<uint16_t>(c) & uint16_t(0x3)) << kTextureFilterShift;
}

} // namespace Fire2D::IO
