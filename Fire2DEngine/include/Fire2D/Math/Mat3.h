#pragma once
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include <cmath>

namespace Fire2D::Math {

// Mat3 хранится в column-major порядке: m[col*3 + row].
// Используется в первую очередь как 2D-трансформ (homogeneous 3x3).
struct Mat3 {
    float m[9] = {
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 1.0f,
    };

    constexpr Mat3() = default;
    constexpr Mat3(float a, float b, float c,
                   float d, float e, float f,
                   float g, float h, float i)
        : m{ a, b, c, d, e, f, g, h, i } {}

    float&       operator()(int col, int row)       { return m[col * 3 + row]; }
    const float& operator()(int col, int row) const { return m[col * 3 + row]; }

    const float* Data() const { return m; }
    float*       Data()       { return m; }

    static Mat3 Identity() { return Mat3{}; }

    static Mat3 Translation(Vec2 t) {
        Mat3 r;
        r(2, 0) = t.x;
        r(2, 1) = t.y;
        return r;
    }

    static Mat3 Scale(Vec2 s) {
        Mat3 r;
        r(0, 0) = s.x;
        r(1, 1) = s.y;
        return r;
    }

    static Mat3 Rotation(float rad) {
        const float c = std::cos(rad), s = std::sin(rad);
        Mat3 r;
        r(0, 0) =  c; r(0, 1) = s;
        r(1, 0) = -s; r(1, 1) = c;
        return r;
    }

    Mat3 operator*(const Mat3& b) const {
        Mat3 r{};
        for (int col = 0; col < 3; ++col) {
            for (int row = 0; row < 3; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 3; ++k)
                    sum += (*this)(k, row) * b(col, k);
                r(col, row) = sum;
            }
        }
        return r;
    }

    Vec3 operator*(Vec3 v) const {
        return {
            (*this)(0,0)*v.x + (*this)(1,0)*v.y + (*this)(2,0)*v.z,
            (*this)(0,1)*v.x + (*this)(1,1)*v.y + (*this)(2,1)*v.z,
            (*this)(0,2)*v.x + (*this)(1,2)*v.y + (*this)(2,2)*v.z,
        };
    }

    // Применить как 2D-трансформ: результат - Vec2, w=1 подразумевается.
    Vec2 TransformPoint(Vec2 p) const {
        Vec3 r = (*this) * Vec3{ p.x, p.y, 1.0f };
        return { r.x, r.y };
    }
    Vec2 TransformDirection(Vec2 d) const {
        Vec3 r = (*this) * Vec3{ d.x, d.y, 0.0f };
        return { r.x, r.y };
    }
};

} // namespace Fire2D::Math
