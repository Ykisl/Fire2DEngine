#pragma once
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Vec4.h"
#include <cmath>

namespace Fire2D::Math {

// Mat4 хранится в column-major порядке (как GLSL/GL): m[col*4 + row].
// Прямая загрузка в glUniformMatrix4fv с transpose=GL_FALSE.
struct Mat4 {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };

    constexpr Mat4() = default;

    float&       operator()(int col, int row)       { return m[col * 4 + row]; }
    const float& operator()(int col, int row) const { return m[col * 4 + row]; }

    const float* Data() const { return m; }
    float*       Data()       { return m; }

    static Mat4 Identity() { return Mat4{}; }

    static Mat4 Translation(Vec3 t) {
        Mat4 r;
        r(3, 0) = t.x;
        r(3, 1) = t.y;
        r(3, 2) = t.z;
        return r;
    }

    static Mat4 Scale(Vec3 s) {
        Mat4 r;
        r(0, 0) = s.x;
        r(1, 1) = s.y;
        r(2, 2) = s.z;
        return r;
    }

    static Mat4 RotationX(float rad) {
        const float c = std::cos(rad), s = std::sin(rad);
        Mat4 r;
        r(1,1) =  c; r(1,2) = s;
        r(2,1) = -s; r(2,2) = c;
        return r;
    }

    static Mat4 RotationY(float rad) {
        const float c = std::cos(rad), s = std::sin(rad);
        Mat4 r;
        r(0,0) = c; r(0,2) = -s;
        r(2,0) = s; r(2,2) =  c;
        return r;
    }
    
    static Mat4 RotationZ(float rad) {
        const float c = std::cos(rad), s = std::sin(rad);
        Mat4 r;
        r(0,0) =  c; r(0,1) = s;
        r(1,0) = -s; r(1,1) = c;
        return r;
    }

    // Ортогональная проекция, GL-convention: z в [-1, 1]. Y-up.
    static Mat4 Ortho(float left, float right, float bottom, float top,
                      float zNear, float zFar) {
        Mat4 r{};
        r(0, 0) =  2.0f / (right - left);
        r(1, 1) =  2.0f / (top - bottom);
        r(2, 2) = -2.0f / (zFar - zNear);
        r(3, 0) = -(right + left)   / (right - left);
        r(3, 1) = -(top   + bottom) / (top   - bottom);
        r(3, 2) = -(zFar  + zNear)  / (zFar  - zNear);
        r(3, 3) =  1.0f;
        return r;
    }

    // Перспективная проекция (fovY в радианах). GL-convention.
    static Mat4 Perspective(float fovY, float aspect, float zNear, float zFar) {
        const float f = 1.0f / std::tan(fovY * 0.5f);
        Mat4 r{};
        r(0, 0) = f / aspect;
        r(1, 1) = f;
        r(2, 2) = (zFar + zNear) / (zNear - zFar);
        r(2, 3) = -1.0f;
        r(3, 2) = (2.0f * zFar * zNear) / (zNear - zFar);
        r(3, 3) = 0.0f;
        return r;
    }

    Mat4 operator*(const Mat4& b) const {
        Mat4 r{};
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k)
                    sum += (*this)(k, row) * b(col, k);
                r(col, row) = sum;
            }
        }
        return r;
    }

    Vec4 operator*(Vec4 v) const {
        return {
            (*this)(0,0)*v.x + (*this)(1,0)*v.y + (*this)(2,0)*v.z + (*this)(3,0)*v.w,
            (*this)(0,1)*v.x + (*this)(1,1)*v.y + (*this)(2,1)*v.z + (*this)(3,1)*v.w,
            (*this)(0,2)*v.x + (*this)(1,2)*v.y + (*this)(2,2)*v.z + (*this)(3,2)*v.w,
            (*this)(0,3)*v.x + (*this)(1,3)*v.y + (*this)(2,3)*v.z + (*this)(3,3)*v.w,
        };
    }

    Vec3 TransformPoint(Vec3 p) const {
        Vec4 r = (*this) * Vec4{ p, 1.0f };
        return { r.x, r.y, r.z };
    }
    Vec3 TransformDirection(Vec3 d) const {
        Vec4 r = (*this) * Vec4{ d, 0.0f };
        return { r.x, r.y, r.z };
    }

    Mat4 Transposed() const {
        Mat4 r{};
        for (int c = 0; c < 4; ++c)
            for (int rr = 0; rr < 4; ++rr)
                r(rr, c) = (*this)(c, rr);
        return r;
    }
};

} // namespace Fire2D::Math
