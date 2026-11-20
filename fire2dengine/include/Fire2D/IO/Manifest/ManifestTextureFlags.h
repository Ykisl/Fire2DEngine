#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Параметры texture-записи манифеста (ManifestEntry::textureFlags): preload
// грузит текстуру так же, как её загрузит потребитель - кэш AssetManager по
// пути, параметры решает первая загрузка. 0 - TextureOptions по умолчанию.
//   texture "Avatar/Body" wrap=repeat mipmaps=true filter=nearest
enum ManifestTextureFlags : uint16_t {
    kManifestTextureRepeat  = 1u << 0,   // wrap=repeat: U и V
    kManifestTextureMipmaps = 1u << 1,   // mipmaps=true
    kManifestTextureNearest = 1u << 2,   // filter=nearest: min и mag
};

} // namespace Fire2D::IO
