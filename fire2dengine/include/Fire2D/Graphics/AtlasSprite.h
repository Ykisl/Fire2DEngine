#pragma once

#include "Fire2D/Sprite.h"

namespace Fire2D::Graphics {

// Совместимое имя ассета спрайта из атласа. Graphics::Sprite остаётся
// внутренней render-структурой с позицией, поворотом и цветом.
using AtlasSprite = Fire2D::Sprite;

} // namespace Fire2D::Graphics
