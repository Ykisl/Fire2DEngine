#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"

#include <memory>

namespace Fire2D::Graphics {
using namespace Math;

// Простейший спрайт: текстура + трансформ + цвет + область UV.
// Мировая точка привязки — position. origin задаёт, где в спрайте эта
// точка находится в нормализованных координатах [0..1]:
//   (0, 0)   — нижний-левый угол,
//   (0.5, 0.5) — центр (по умолчанию),
//   (1, 1)   — верхний-правый.
struct Sprite {
    std::shared_ptr<Texture> texture;
    Vec2  position = { 0.0f, 0.0f };
    Vec2  size     = { 1.0f, 1.0f };
    Vec2  origin   = { 0.5f, 0.5f };
    float rotation = 0.0f; // радианы
    Fire2D::Color color = Fire2D::Color::White();
    Rect          uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }; // sub-region в текстуре

    // Runtime mirror (Unity-style). НЕ трогает texture/uvRect — просто свапает
    // U/V границы при сборке quad'а. Удобно для "герой смотрит влево/вправо":
    //   sr->flipX = (velocity.x < 0);
    bool flipX = false;
    bool flipY = false;
};

} // namespace Fire2D::Graphics
