#pragma once

#include "Fire2D/Graphics/Text/FontBinaryFlags.h"
#include "Fire2D/Graphics/Text/FontBinaryGlyph.h"
#include "Fire2D/Graphics/Text/FontBinaryHeader.h"

#include <cstdint>

// .fnt — формат, который генерит Tools/Fire2DFontc и грузит Font::FromFile.
//
// Аналог Fire2DShaderc + .shader.bin для шейдеров: TTF/OTF никогда не
// загружается в рантайме, шрифт пеким offline один раз — на диске лежит
// плотный массив (header + glyph table + raw R8 atlas pixels).
//
// Layout (little-endian, packed):
//
//   FontBinaryHeader header;
//   FontBinaryGlyph  glyphs[glyphCount];
//   uint8_t          atlasR8[atlasWidth * atlasHeight];
//
// SDF атлас (kFontFlag_SDF) хранит signed distance; 0.5 = кромка глифа.
// Runtime раскладывает R8 → RGBA8 (1,1,1,distance) и UI слой выбирает
// SDF_Text шейдер для smoothstep'а.

namespace Fire2D::Graphics {

inline constexpr char     kFontBinaryMagic[8] = { 'F','2','D','F','N','T','_','_' };
inline constexpr uint32_t kFontBinaryVersion  = 2;

} // namespace Fire2D::Graphics
