#pragma once

#include "Fire2D/Physics/Collider.h"

#include <cmath>
#include <vector>

namespace Fire2D {
using namespace Math;

// PolygonCollider - выпуклый многоугольник.
//
// Vertices задаются в local-space объекта, в порядке CCW (against против
// часовой стрелки в Y-up системе движка). Должны образовывать convex shape:
// narrowphase предполагает convexity для SAT, без проверок (debug-fail
// gracefully - может дать неверные contacts).
//
// Учитывает transform.position()/rotation()/scale() - вершины собираются
// в world-space через `WorldVertices()`. Для inertia (Rigidbody2D::
// RecomputeInertia) используется стандартная формула polygon moment-of-
// inertia с предположением что local origin находится в центре масс.
//
// Use case: треугольники, ромбы, шестиугольники, custom shapes (camera
// frustum colliders, organic terrain pieces, не-AABB hitboxes).
class FIRE2D_EXPORT PolygonCollider : public Collider {
public:
    std::vector<Vec2> vertices;

    PolygonCollider() = default;
    explicit PolygonCollider(std::vector<Vec2> verts) : vertices(std::move(verts)) {}

    // Вершины в world-space - применён offset + rotation + scale.
    std::vector<Vec2> WorldVertices() const {
        std::vector<Vec2> out;
        out.reserve(vertices.size());
        if (!gameObject) return out;
        const Vec2  pos = WorldCenter();   // включает offset + parent transform
        const float rot = gameObject->transform.Rotation2D();
        const Vec2  s   = gameObject->transform.scale();
        const float c   = std::cos(rot), si = std::sin(rot);
        for (const Vec2& v : vertices) {
            const float sx = v.x * s.x, sy = v.y * s.y;  // scale в local
            out.push_back({ pos.x + c * sx - si * sy,
                            pos.y + si * sx + c * sy });
        }
        return out;
    }

    Rect GetBounds() const override {
        const auto wv = WorldVertices();
        if (wv.empty()) {
            const Vec2 c = gameObject ? WorldCenter() : Vec2{ 0, 0 };
            return { c.x, c.y, 0, 0 };
        }
        float xmin = wv[0].x, xmax = wv[0].x;
        float ymin = wv[0].y, ymax = wv[0].y;
        for (const Vec2& v : wv) {
            if (v.x < xmin) xmin = v.x; else if (v.x > xmax) xmax = v.x;
            if (v.y < ymin) ymin = v.y; else if (v.y > ymax) ymax = v.y;
        }
        return { xmin, ymin, xmax - xmin, ymax - ymin };
    }

    // --- Фабрики типичных форм -----------------------------------------------
    // Правильный многоугольник (n-сторонник) вписанный в окружность радиуса r.
    // Origin = центр фигуры (хорошо для inertia).
    static std::vector<Vec2> Regular(int sides, float radius) {
        std::vector<Vec2> v;
        if (sides < 3) sides = 3;
        v.reserve(sides);
        const float step = 2.0f * 3.14159265358979323846f / static_cast<float>(sides);
        for (int i = 0; i < sides; ++i) {
            const float a = step * static_cast<float>(i);
            v.push_back({ radius * std::cos(a), radius * std::sin(a) });
        }
        return v;
    }
};

} // namespace Fire2D
