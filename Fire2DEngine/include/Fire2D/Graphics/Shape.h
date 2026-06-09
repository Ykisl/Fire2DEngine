#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Stroke.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>
#include <vector>

namespace Fire2D::Graphics {
using namespace Math;

// Shape — единица vector-графики для ShapeRenderer. Tagged union (по kind'у)
// чтобы поместиться в один тип без heap allocation per shape. Каждый shape
// несёт собственный Stroke.
//
// Координаты в LOCAL-space owning GameObject'а — на render Phase 2 ShapeRenderer
// применяет transform (TRS) ко всем точкам / control point'ам. Это позволяет
// move/rotate/scale сложную векторную композицию как один objedinatedoms.
//
// Используй factory-функции вместо ручного заполнения полей — они set'ят kind
// и нужные поля корректно.
struct Shape {
    enum class Kind : uint8_t {
        Line       = 0,   // a → b
        Polyline   = 1,   // points[], closed
        Box        = 2,   // rect (axis-aligned)
        OBB        = 3,   // center + halfSize + rotation
        Circle     = 4,   // center + radius + segments
        Bezier     = 5,   // cubic: a=p0, b=c1, c=c2, d=p3, segments
        QuadBezier = 6,   // quadratic: a=p0, b=c1, c=p2, segments
        CatmullRom = 7,   // points[] (≥2 для closed, ≥4 для open), closed, segments per span
    };

    Kind   kind   = Kind::Line;
    Stroke stroke;

    // Position data — поле используется в зависимости от kind'а. Лишние
    // оставляются default-initialized.
    std::vector<Vec2> points;   // Polyline, CatmullRom
    Vec2  a{ 0, 0 }, b{ 0, 0 }, c{ 0, 0 }, d{ 0, 0 };
    Rect  rect{ 0, 0, 0, 0 };
    Vec2  center{ 0, 0 };
    Vec2  halfSize{ 0, 0 };
    float radius   = 0.0f;
    float rotation = 0.0f;
    bool  closed   = false;
    int   segments = 24;        // Circle, кривые — кол-во подразделений

    // --- Factories ----------------------------------------------------------
    static Shape Line(Vec2 a, Vec2 b, Stroke s = {}) {
        Shape sh; sh.kind = Kind::Line; sh.stroke = s; sh.a = a; sh.b = b; return sh;
    }
    static Shape Polyline(std::vector<Vec2> pts, bool closed = false, Stroke s = {}) {
        Shape sh; sh.kind = Kind::Polyline; sh.stroke = s;
        sh.points = std::move(pts); sh.closed = closed; return sh;
    }
    static Shape Box(Rect r, Stroke s = {}) {
        Shape sh; sh.kind = Kind::Box; sh.stroke = s; sh.rect = r; return sh;
    }
    static Shape OBB(Vec2 center, Vec2 halfSize, float rotation, Stroke s = {}) {
        Shape sh; sh.kind = Kind::OBB; sh.stroke = s;
        sh.center = center; sh.halfSize = halfSize; sh.rotation = rotation; return sh;
    }
    static Shape Circle(Vec2 center, float radius, int segments = 24, Stroke s = {}) {
        Shape sh; sh.kind = Kind::Circle; sh.stroke = s;
        sh.center = center; sh.radius = radius; sh.segments = segments; return sh;
    }
    // Cubic Bezier: p0 → p3 через control points c1, c2.
    static Shape Bezier(Vec2 p0, Vec2 c1, Vec2 c2, Vec2 p3, int segments = 24, Stroke s = {}) {
        Shape sh; sh.kind = Kind::Bezier; sh.stroke = s;
        sh.a = p0; sh.b = c1; sh.c = c2; sh.d = p3; sh.segments = segments; return sh;
    }
    // Quadratic Bezier: p0 → p2 через control point c1.
    static Shape QuadBezier(Vec2 p0, Vec2 c1, Vec2 p2, int segments = 24, Stroke s = {}) {
        Shape sh; sh.kind = Kind::QuadBezier; sh.stroke = s;
        sh.a = p0; sh.b = c1; sh.c = p2; sh.segments = segments; return sh;
    }
    // Catmull-Rom spline через points'ы (центрипетальная α=0.5). closed замыкает
    // кольцо; для open требуется ≥2 точек (endpoint'ы duplicate'ятся как ghost
    // controls). segmentsPerSpan = subdivisions между парой соседних points'ов.
    static Shape CatmullRom(std::vector<Vec2> pts, bool closed = false,
                             int segmentsPerSpan = 16, Stroke s = {})
    {
        Shape sh; sh.kind = Kind::CatmullRom; sh.stroke = s;
        sh.points = std::move(pts); sh.closed = closed; sh.segments = segmentsPerSpan; return sh;
    }
};

} // namespace Fire2D::Graphics
