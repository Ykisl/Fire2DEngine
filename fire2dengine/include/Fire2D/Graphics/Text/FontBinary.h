#pragma once

#include "Fire2D/Graphics/Text/FontBinaryFlags.h"
#include "Fire2D/Graphics/Text/FontBinaryGlyph.h"
#include "Fire2D/Graphics/Text/FontBinaryHeader.h"

#include <cstdint>

// .fnt - формат, который генерит tools/Fire2DFontc и грузит Font::FromFile.
//
// Аналог Fire2DShaderc + .fgs для шейдеров: TTF/OTF, листы глифов и BMFont
// никогда не разбираются в рантайме - шрифт пекётся offline один раз, на
// диске лежит плотный массив.
//
// Layout (little-endian, packed):
//
//   FontBinaryHeader   header;                      (64 байта)
//   FontBinaryGlyph    glyphs[glyphCount];          (44 байта: + page)
//   FontBinaryKerning  kerning[kerningCount];
//   FontBinaryAtlasRef atlases[atlasRefCount];      (заимствованные страницы 1..N)
//   char               strings[stringPoolSize];     (пути атласов)
//   uint8_t            atlas[atlasWidth * atlasHeight * bpp];   свой атлас
//                      (страница 0; bpp = 4 при kFontFlag_RGBA, иначе 1 - R8;
//                      0 x 0 - все глифы из заимствованных атласов)
//
// Страницы: глиф рисуется текстурой своей страницы - собственного атласа
// шрифта (TTF / листы / BMFont / отдельные картинки, пиксели скопированы при
// куке) или атласа спрайтов (пиксели не копируются, текстура общая со
// спрайтами этого атласа). Атлас top-down (строка 0 - верх). SDF-атлас
// (kFontType_Sdf) хранит signed distance; 0.5 = кромка глифа. R8 runtime
// раскладывает в RGBA8 (1,1,1,a).

namespace Fire2D::Graphics {

inline constexpr char     kFontBinaryMagic[8] = { 'F','2','D','F','N','T','_','_' };
inline constexpr uint32_t kFontBinaryVersion  = 3;

} // namespace Fire2D::Graphics
