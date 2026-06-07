#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Формат пикселей в .texture blob'е. Mapping в RHI::PixelFormat происходит
// на runtime при upload'е. Сейчас в v1 — только uncompressed; BC1/BC3/BC7/
// ETC2 добавятся как новые значения, старые .texture продолжат читаться.
enum class TextureFormat : uint16_t {
    Unknown = 0,
    RGBA8   = 1,   // 4 bpp, sRGB или Linear (см. TextureFlags::SRgb)
    R8      = 2,   // 1 bpp, single channel
};

} // namespace Fire2D::IO
