#pragma once
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::Math {

// AABB-прямоугольник: нижний-левый угол + размер. Y-вверх.
struct Rect {
    float x = 0.0f, y = 0.0f;
    float width = 0.0f, height = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(float x_, float y_, float w, float h)
        : x(x_), y(y_), width(w), height(h) {}
    constexpr Rect(Vec2 pos, Vec2 size)
        : x(pos.x), y(pos.y), width(size.x), height(size.y) {}

    constexpr float Left()   const { return x; }
    constexpr float Right()  const { return x + width; }
    constexpr float Bottom() const { return y; }
    constexpr float Top()    const { return y + height; }

    constexpr Vec2 Min()    const { return { x, y }; }
    constexpr Vec2 Max()    const { return { x + width, y + height }; }
    constexpr Vec2 Size()   const { return { width, height }; }
    constexpr Vec2 Center() const { return { x + width * 0.5f, y + height * 0.5f }; }

    constexpr bool Contains(Vec2 p) const {
        return p.x >= Left() && p.x <= Right() && p.y >= Bottom() && p.y <= Top();
    }
    constexpr bool Intersects(const Rect& o) const {
        return !(o.Right() < Left()   || o.Left()   > Right() ||
                 o.Top()   < Bottom() || o.Bottom() > Top());
    }
};

} // namespace Fire2D::Math
