#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LineJoin.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Renderer.h"

#include <vector>

namespace Fire2D {
using namespace Math;

// LineRenderer - компонент для persistent ломаной (rope, trail, trajectory).
// Хранит список точек; рендерится в одной общей LineBatch сцены каждый кадр.
//
// Пример:
//   auto* lr = AddComponent<LineRenderer>();
//   lr->color     = { 1, 0.5f, 0, 0.8f };
//   lr->thickness = 0.1f;
//   lr->closed    = false;
//   lr->SetPoints({{0,0}, {2,1}, {4,0}, {6,2}});
//
// Точки - в world-координатах. Для trail'а обновляй каждый кадр из кода игры.
// Для локальных trail'ов относительно объекта - преобразуй через transform сам.
class FIRE2D_EXPORT LineRenderer : public Renderer {
public:
    std::vector<Vec2> points;
    Color color     = Color::White();
    float thickness = 0.05f;
    bool  closed    = false;
    // enabled / sortingLayer / sortingOrder / material - НАСЛЕДУЮТСЯ от Renderer.
    // LineRenderer теперь полноценный world-рендерер (провод/верёвка/trail),
    // сортируется и рисуется ВПЕРЕМЕШКУ со спрайтами (не overlay). Debug:: -
    // отдельный always-on-top overlay.

    // Corner join - Miter (default, smooth) / Bevel (flat) / Round (arc fan).
    // Bevel/Round имеют небольшой inner-side overlap; для alpha-blend используй
    // Miter (без overlap'а через intersection-vertex).
    Graphics::LineJoin join          = Graphics::LineJoin::Miter;
    float              miterLimit    = 10.0f;   // clamp spike при sharp angles
    int                roundSegments = 6;       // подразделения arc fan для Round

    // --- Renderer overrides ---
    void       Render(Graphics::RenderContext& ctx) override; // → ctx.Lines().AddPolyline
    std::optional<Math::Bounds> WorldBounds() const override;  // точки + полутолщина (с miter-углами), z = 0

    void SetPoints(std::vector<Vec2> pts) { points = std::move(pts); }
    void AddPoint(Vec2 p)                 { points.push_back(p); }
    void Clear()                          { points.clear(); }
};

} // namespace Fire2D
