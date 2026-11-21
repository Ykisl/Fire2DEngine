#pragma once

#include "Fire2D/IO/Texture/TextureData.h"

// Распаковка данных текстуры, которые текущее устройство не читает как есть
// (Texture::Create / Texture::PrepareData): BC7 -> RGBA8, BC6H -> RGBA16F, строки
// сверху вниз. Решение - GetTextureFormatSupport(data).

namespace Fire2D::Graphics::detail {

// true - распакованные данные в out; false - распаковка не нужна (данные годятся
// как есть или их формат не блочный).
bool DecodeForDevice(const IO::TextureData& in, IO::TextureData& out);

} // namespace Fire2D::Graphics::detail
