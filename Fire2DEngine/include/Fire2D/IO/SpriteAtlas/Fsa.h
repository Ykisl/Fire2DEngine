#pragma once

#include "Fire2D/IO/SpriteAtlas/FsaHeader.h"
#include "Fire2D/IO/SpriteAtlas/FsaSpriteEntry.h"

#include <cstdint>

// .fsa (Fire Sprite Atlas) — prebake'нутая мета-инфо для группы спрайтов,
// упакованных в один атлас (`<name>_atlas.texture`). Запекается
// Fire2DAtlasc'ом из текстового `.spriteatlas` файла.
//
// LAYOUT (little-endian, packed):
//
//   FsaHeader                   (36 B)
//   FsaSpriteEntry[spriteCount] (40 B каждая)
//   StringPool                  (UTF-8: name'ы спрайтов + path атласной текстуры)
//
// Runtime: SpriteAtlas::FromMemory парсит blob, грузит attached texture
// через Assets::LoadTexture(texturePath) — texture path хранится в pool
// в формате "<name>_atlas" (URI-friendly stem, без префикса).

namespace Fire2D::IO {

inline constexpr char     kFsaBinaryMagic[4] = { 'F', '2', 'D', 'A' };
inline constexpr uint16_t kFsaBinaryVersion  = 1;

} // namespace Fire2D::IO
