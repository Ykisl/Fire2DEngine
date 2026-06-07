#pragma once

#include "Fire2D/IO/Texture/TextureFlags.h"
#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/IO/Texture/TextureHeader.h"

#include <cstdint>

// .texture (Fire2D Texture) — offline-bake'нутый формат текстур, который
// заменяет runtime stb_image-decode. PNG/JPG/TGA декодируются один раз
// Fire2DTexc'ом, на диск ложится плотный pixel blob + опциональный mipchain.
//
// LAYOUT (little-endian, packed):
//
//   TextureHeader header;       (28 байт)
//   uint8_t       mipchain[];   (header.dataSize байт; mip0, mip1, ...)
//
// При TextureFlags::FlipYBaked pixel rows для mip 0 уже flip'нуты вертикально
// (origin = bottom-left). Это позволяет skip runtime-flip при upload'е.

namespace Fire2D::IO {

inline constexpr char     kTextureBinaryMagic[4] = { 'F', '2', 'D', 'T' };
inline constexpr uint16_t kTextureBinaryVersion  = 1;

// Bytes per pixel для format. 0 если formats unknown / compressed.
inline uint32_t TextureBytesPerPixel(TextureFormat fmt) {
    switch (fmt) {
        case TextureFormat::RGBA8: return 4;
        case TextureFormat::R8:    return 1;
        default:                   return 0;
    }
}

} // namespace Fire2D::IO
