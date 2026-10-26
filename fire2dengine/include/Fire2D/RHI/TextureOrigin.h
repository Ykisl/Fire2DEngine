#pragma once

#include <cstdint>

namespace Fire2D::RHI {

// Куда указывает (0, 0) в UV для bound texture в shader'е.
// Зависит от backend convention'а.
//
// - TopLeft  - UV(0,0) сэмплит top-left pixel изображения. Native для
//   D3D, Metal, Vulkan, 3DS PICA200. Совпадает с engine top-down
//   convention для pixel data в памяти (см. Texture::FromPixels).
//
// - BottomLeft - UV(0,0) сэмплит bottom-left pixel. Native для OpenGL /
//   GLES / WebGL. Чтобы сохранить engine top-down convention, GL backend
//   flip'ает rows на upload - то есть в GPU-памяти текстура лежит
//   bottom-up, а shader UV "видит" то что в исходных pixel data было
//   сверху как BOTTOM. Все встроенные Fire2D шейдеры compensirovannye;
//   проблемы возникают только при interop с external API (когда внешний
//   код сэмплит native UV без знания конвенции).
//
// Используй `IRenderDevice::Origin()` чтобы узнать convention'у backend'а;
// `IsYFlipped()` - convenience-bool для типичной проверки.
enum class TextureOrigin : uint8_t {
    TopLeft    = 0,
    BottomLeft = 1,
};

} // namespace Fire2D::RHI
