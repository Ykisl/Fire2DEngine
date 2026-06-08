#pragma once

#include "Fire2D/IO/Sprite/FsprHeader.h"

#include <cstdint>

// .fspr (Fire Sprite, single) — standalone sprite metadata. Один blob =
// один sprite, ссылающийся на отдельную `.texture` по URI. Запекается
// Fire2DSpritec'ом из текстового `.sprite` файла (declaration).
//
// LAYOUT (little-endian, packed):
//
//   FsprHeader (48 B)
//   StringPool (UTF-8: name + texturePath)
//
// Runtime: AssetManager::LoadSprite парсит, грузит attached texture через
// Assets::LoadTexture(texturePath), регистрирует AtlasSprite в global
// registry под именем `name`. Дальше Assets::GetSprite(name) даёт sprite
// в O(1), полностью одинаково с атласным sprite'ом.

namespace Fire2D::IO {

inline constexpr char     kFsprBinaryMagic[4] = { 'F', '2', 'S', 'P' };
inline constexpr uint16_t kFsprBinaryVersion  = 1;

} // namespace Fire2D::IO
