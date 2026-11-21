#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Формат данных текстурного ассета (Unity TextureFormat): как лежат уровни в
// TextureData и в запечённом файле. Формат устройства - RHI::PixelFormat (Unity
// GraphicsFormat), сопоставление - при создании Graphics::Texture. Новые форматы -
// новые значения: старые ассеты продолжают читаться.
enum class TextureFormat : uint16_t {
    Unknown = 0,
    RGBA8   = 1,   // 4 байта на пиксель; цвет - sRGB или линейный (TextureData::srgb)
    R8      = 2,   // 1 байт на пиксель, один канал (маски, данные)
    BC7     = 3,   // блоки 4x4 по 16 байт (8 бит на пиксель), RGBA; sRGB - TextureData::srgb
    BC6H    = 4,   // блоки 4x4 по 16 байт, RGB half float без знака (HDR)
    RGBA16F = 5,   // 8 байт на пиксель, half float (HDR без сжатия, распакованный BC6H)
};

inline bool IsBlockCompressed(TextureFormat f) {
    return f == TextureFormat::BC7 || f == TextureFormat::BC6H;
}

// Байт на пиксель; 0 - блочный или неизвестный формат.
inline uint32_t TextureBytesPerPixel(TextureFormat f) {
    switch (f) {
        case TextureFormat::RGBA8:   return 4;
        case TextureFormat::R8:      return 1;
        case TextureFormat::RGBA16F: return 8;
        default:                     return 0;
    }
}

inline bool IsKnownTextureFormat(TextureFormat f) {
    return IsBlockCompressed(f) || TextureBytesPerPixel(f) != 0;
}

// Байт на уровень width x height (блоки - целыми 4x4 по 16 байт).
inline uint64_t TextureLevelBytes(TextureFormat f, uint32_t width, uint32_t height) {
    if (IsBlockCompressed(f)) return uint64_t((width + 3) / 4) * ((height + 3) / 4) * 16;
    return uint64_t(width) * height * TextureBytesPerPixel(f);
}

// "RGBA8" / "R8" / "BC7" / "BC6H" / "RGBA16F" / "Unknown" - для логов.
inline const char* TextureFormatName(TextureFormat f) {
    switch (f) {
        case TextureFormat::RGBA8:   return "RGBA8";
        case TextureFormat::R8:      return "R8";
        case TextureFormat::BC7:     return "BC7";
        case TextureFormat::BC6H:    return "BC6H";
        case TextureFormat::RGBA16F: return "RGBA16F";
        default:                     return "Unknown";
    }
}

} // namespace Fire2D::IO
