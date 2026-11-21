#pragma once

#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/RHI/TextureTypes.h"

// Формат данных текстуры (IO::TextureFormat, Unity TextureFormat) -> формат
// устройства (RHI::PixelFormat, Unity GraphicsFormat). Общее для Texture::Create и
// запроса поддержки.

namespace Fire2D::Graphics::detail {

inline RHI::PixelFormat NativePixelFormat(IO::TextureFormat format, bool srgb) {
    switch (format) {
        case IO::TextureFormat::RGBA8:   return srgb ? RHI::PixelFormat::RGBA8_SRGB : RHI::PixelFormat::RGBA8;
        case IO::TextureFormat::R8:      return RHI::PixelFormat::R8;        // данные, не цвет: без sRGB
        case IO::TextureFormat::BC7:     return srgb ? RHI::PixelFormat::BC7_SRGB : RHI::PixelFormat::BC7;
        case IO::TextureFormat::BC6H:    return RHI::PixelFormat::BC6H;      // HDR - всегда линейный
        case IO::TextureFormat::RGBA16F: return RHI::PixelFormat::RGBA16F;
        default:                         return RHI::PixelFormat::Unknown;
    }
}

// Во что распаковывается блочный формат на CPU (IO::BlockCompression).
inline IO::TextureFormat DecodedTextureFormat(IO::TextureFormat format) {
    return format == IO::TextureFormat::BC6H ? IO::TextureFormat::RGBA16F : IO::TextureFormat::RGBA8;
}

} // namespace Fire2D::Graphics::detail
