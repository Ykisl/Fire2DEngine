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

} // namespace Fire2D::IO
