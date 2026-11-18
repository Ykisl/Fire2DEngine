#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Shape.h"
#include "Fire2D/Scene/Renderer.h"

#include <utility>
#include <vector>

namespace Fire2D {
namespace Graphics { class LineBatch; }
using namespace Math;

// ShapeRenderer - production-grade vector graphics component. В отличие
// от Debug::Draw* (immediate-mode overlay, always on top), shapes здесь
// рисуются в обычном sorted-проходе - уважают sortingLayer, parent transform,
// каждый shape со своим Stroke (color/thickness/join).
//
// Use cases: hand-drawn UI accents, neon outlines, terrain strips, magic
// circles, vector логотипы, hitbox visualization для production billboard'ов,
// trail'ы со сложной геометрией.
//
// Координаты shape'ов - в LOCAL-space (`gameObject->transform` применяется
// на render). Move/rotate/scale всего vector-объекта = move владельца.
//
// Пример:
//   auto* go = Instantiate<GameObject>();
//   auto* sr = go->AddComponent<ShapeRenderer>();
//   sr->Add(Graphics::Shape::Bezier({0,0}, {1,3}, {3,-3}, {4,0}, 32,
//       Graphics::Stroke{ .color = Color::Cyan(), .thickness = 0.08f }));
//   sr->Add(Graphics::Shape::Circle({0,0}, 0.5f, 64,
//       Graphics::Stroke{ .color = Color::Yellow(), .thickness = 0.04f,
//                          .join  = Graphics::LineJoin::Miter }));
class FIRE2D_EXPORT ShapeRenderer : public Renderer {
public:
    std::vector<Graphics::Shape> shapes;
    // enabled / sortingLayer / sortingOrder / material - НАСЛЕДУЮТСЯ от Renderer.
    // ShapeRenderer - world vector-graphics, сортируется/рисуется вперемешку со
    // спрайтами (уважает sortingLayer/order). Debug:: - отдельный overlay сверху.

    // Add raw Shape - берёт ownership через move.
    Graphics::Shape& Add(Graphics::Shape s) {
        shapes.push_back(std::move(s));
        return shapes.back();
    }

    void Clear() { shapes.clear(); }

    // Convenience inline-builders - копируют идиомы factory.
    Graphics::Shape& AddLine(Vec2 a, Vec2 b, Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::Line(a, b, s));
    }
    Graphics::Shape& AddPolyline(std::vector<Vec2> pts, bool closed = false,
                                   Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::Polyline(std::move(pts), closed, s));
    }
    Graphics::Shape& AddBox(Rect r, Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::Box(r, s));
    }
    Graphics::Shape& AddOBB(Vec2 center, Vec2 halfSize, float rotation,
                              Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::OBB(center, halfSize, rotation, s));
    }
    Graphics::Shape& AddCircle(Vec2 center, float radius, int segments = 24,
                                 Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::Circle(center, radius, segments, s));
    }
    Graphics::Shape& AddBezier(Vec2 p0, Vec2 c1, Vec2 c2, Vec2 p3,
                                 int segments = 24, Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::Bezier(p0, c1, c2, p3, segments, s));
    }
    Graphics::Shape& AddQuadBezier(Vec2 p0, Vec2 c1, Vec2 p2,
                                     int segments = 24, Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::QuadBezier(p0, c1, p2, segments, s));
    }
    Graphics::Shape& AddCatmullRom(std::vector<Vec2> pts, bool closed = false,
                                     int segmentsPerSpan = 16,
                                     Graphics::Stroke s = {}) {
        return Add(Graphics::Shape::CatmullRom(std::move(pts), closed, segmentsPerSpan, s));
    }

    // Tessellate all shapes, apply parent transform, push to LineBatch.
    // Используется и из Render(ctx) (мировой batch), и при прямой отрисовке.
    void RenderTo(Graphics::LineBatch& batch) const;

    // --- Renderer overrides ---
    void Render(Graphics::RenderContext& ctx) override;                 // → RenderTo(ctx.Lines())
    std::optional<Math::Bounds> WorldBounds() const override;            // по тесселированным точкам + штрих, z = 0
};

} // namespace Fire2D
