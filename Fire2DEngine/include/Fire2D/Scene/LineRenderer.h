#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/Scene/Component.h"

#include <vector>

namespace Fire2D {
using namespace Math;

// LineRenderer — компонент для persistent ломаной (rope, trail, trajectory).
// Хранит список точек; рендерится в одной общей LineBatch сцены каждый кадр.
//
// Пример:
//   auto* lr = AddComponent<LineRenderer>();
//   lr->color     = { 1, 0.5f, 0, 0.8f };
//   lr->thickness = 0.1f;
//   lr->closed    = false;
//   lr->SetPoints({{0,0}, {2,1}, {4,0}, {6,2}});
//
// Точки — в world-координатах. Для trail'а обновляй каждый кадр из кода игры.
// Для локальных trail'ов относительно объекта — преобразуй через transform сам.
class FIRE2D_EXPORT LineRenderer : public Component {
public:
    std::vector<Vec2> points;
    Vec4  color     = { 1.0f, 1.0f, 1.0f, 1.0f };
    float thickness = 0.05f;
    bool  closed    = false;
    bool  enabled   = true;

    void SetPoints(std::vector<Vec2> pts) { points = std::move(pts); }
    void AddPoint(Vec2 p)                 { points.push_back(p); }
    void Clear()                          { points.clear(); }
};

} // namespace Fire2D
