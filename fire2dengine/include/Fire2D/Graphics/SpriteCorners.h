#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D::Graphics {

struct Sprite;

// Мировые углы quad'а спрайта в порядке bottom-left, bottom-right, top-right,
// top-left - ровно те, что SpriteBatch::Draw кладёт в вершины. Учитывает size,
// origin, поворот (2D fast-path, настоящая 3D-геометрия, legacy
// perspectiveStrength). Общая точка для батча и для границ рендереров
// (SpriteRenderer::WorldBounds), чтобы отсечение не расходилось с картинкой.
FIRE2D_EXPORT void ComputeSpriteCorners(const Sprite& s, Math::Vec3 out[4]);

} // namespace Fire2D::Graphics
