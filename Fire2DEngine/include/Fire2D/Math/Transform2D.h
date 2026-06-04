#pragma once
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Mat3.h"
#include "Fire2D/Math/Mat4.h"
#include <cmath>

namespace Fire2D::Math {

// 2D-трансформ: позиция + угол (в радианах) + масштаб. Порядок применения
// к точке: scale → rotate → translate (стандартно для 2D-спрайтов).
struct Transform2D {
    Vec2  position = { 0.0f, 0.0f };
    float rotation = 0.0f; // радианы
    Vec2  scale    = { 1.0f, 1.0f };

    Mat3 ToMat3() const {
        const float c = std::cos(rotation), s = std::sin(rotation);
        // Порядок: T * R * S, column-major.
        Mat3 r;
        r(0, 0) =  c * scale.x; r(0, 1) = s * scale.x;
        r(1, 0) = -s * scale.y; r(1, 1) = c * scale.y;
        r(2, 0) = position.x;   r(2, 1) = position.y;
        r(2, 2) = 1.0f;
        return r;
    }

    Mat4 ToMat4() const {
        const float c = std::cos(rotation), s = std::sin(rotation);
        Mat4 r;
        r(0, 0) =  c * scale.x; r(0, 1) = s * scale.x;
        r(1, 0) = -s * scale.y; r(1, 1) = c * scale.y;
        r(3, 0) = position.x;   r(3, 1) = position.y;
        return r;
    }
};

} // namespace Fire2D::Math
