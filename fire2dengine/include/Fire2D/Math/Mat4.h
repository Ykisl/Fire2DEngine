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

    // Отражение относительно плоскости dot(n, p) + d = 0 (n - единичная):
    // p' = p - 2 (dot(n, p) + d) n. Зеркальная - det = -1 (обход граней
    // переворачивается). plane = (n.x, n.y, n.z, d).
    static Mat4 Reflection(Vec4 plane) {
        const float x = plane.x, y = plane.y, z = plane.z, d = plane.w;
        Mat4 r;
        r(0, 0) = 1.0f - 2.0f * x * x; r(1, 0) = -2.0f * x * y;       r(2, 0) = -2.0f * x * z;       r(3, 0) = -2.0f * d * x;
        r(0, 1) = -2.0f * y * x;       r(1, 1) = 1.0f - 2.0f * y * y; r(2, 1) = -2.0f * y * z;       r(3, 1) = -2.0f * d * y;
        r(0, 2) = -2.0f * z * x;       r(1, 2) = -2.0f * z * y;       r(2, 2) = 1.0f - 2.0f * z * z; r(3, 2) = -2.0f * d * z;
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

    // Ортогональная проекция (Y-up, right-handed). NDC-depth конвенция выбирается
    // backend'ом, НЕ хардкодится:
    //   zeroToOne = false (ДЕФОЛТ) - GL/GLES NDC depth [-1, 1] (glClipControl
    //     в GLES3 нет, значит GL всегда [-1,1]). Формулы БАЙТ-идентичны прежним.
    //   zeroToOne = true - D3D/Vulkan/Metal NDC depth [0, 1].
    // Camera передаёт сюда IRenderDevice::ClipSpaceDepthZeroToOne() (см.
    // BaseCamera::Projection) - тот же приём, что IsYFlipped() для Y. Math-слой
    // остаётся чистым (про RHI не знает - получает bool сверху).
    static Mat4 Ortho(float left, float right, float bottom, float top,
                      float zNear, float zFar, bool zeroToOne = false) {
        Mat4 r{};
        r(0, 0) =  2.0f / (right - left);
        r(1, 1) =  2.0f / (top - bottom);
        r(3, 0) = -(right + left)   / (right - left);
        r(3, 1) = -(top   + bottom) / (top   - bottom);
        r(3, 3) =  1.0f;
        if (zeroToOne) {
            r(2, 2) = -1.0f / (zFar - zNear);
            r(3, 2) = -zNear / (zFar - zNear);
        } else {
            r(2, 2) = -2.0f / (zFar - zNear);
            r(3, 2) = -(zFar + zNear) / (zFar - zNear);
        }
        return r;
    }

    // Перспективная проекция (fovY в радианах, right-handed). NDC-depth конвенция
    // через zeroToOne - см. Ortho выше. false (дефолт) = GL [-1,1] (байт-идентично
    // прежнему), true = D3D/Vulkan/Metal [0,1].
    static Mat4 Perspective(float fovY, float aspect, float zNear, float zFar,
                            bool zeroToOne = false) {
        const float f = 1.0f / std::tan(fovY * 0.5f);
        Mat4 r{};
        r(0, 0) = f / aspect;
        r(1, 1) = f;
        r(2, 3) = -1.0f;
        r(3, 3) = 0.0f;
        if (zeroToOne) {
            r(2, 2) = zFar / (zNear - zFar);
            r(3, 2) = -(zFar * zNear) / (zFar - zNear);
        } else {
            r(2, 2) = (zFar + zNear) / (zNear - zFar);
            r(3, 2) = (2.0f * zFar * zNear) / (zNear - zFar);
        }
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

    // Numerical 4x4 inverse через cofactor expansion. Возвращает identity если
    // матрица сингулярна (|det| < epsilon) - graceful fallback вместо
    // деления на ноль. Используется для u_InvViewProj в perspective-камере
    // (Ortho хранит analytical-инверсию в Camera::InverseViewProjection).
    static Mat4 Inverse(const Mat4& src) {
        const float* m = src.m;
        float inv[16];

        inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15]
                 + m[9]*m[7]*m[14]  + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
        inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15]
                 - m[8]*m[7]*m[14]  - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
        inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15]
                 + m[8]*m[7]*m[13]  + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
        inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14]
                 - m[8]*m[6]*m[13]  - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];

        inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15]
                 - m[9]*m[3]*m[14]  - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
        inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15]
                 + m[8]*m[3]*m[14]  + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
        inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15]
                 - m[8]*m[3]*m[13]  - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
        inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14]
                 + m[8]*m[2]*m[13]  + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];

        inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15]
                 + m[5]*m[3]*m[14]  + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
        inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15]
                 - m[4]*m[3]*m[14]  - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
        inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15]
                 + m[4]*m[3]*m[13]  + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
        inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14]
                 - m[4]*m[2]*m[13]  - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];

        inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11]
                 - m[5]*m[3]*m[10]  - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
        inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11]
                 + m[4]*m[3]*m[10]  + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
        inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11]
                 - m[4]*m[3]*m[9]   - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
        inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10]
                 + m[4]*m[2]*m[9]   + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];

        float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
        if (det > -1e-12f && det < 1e-12f) return Mat4::Identity();
        det = 1.0f / det;
        Mat4 r{};
        for (int i = 0; i < 16; ++i) r.m[i] = inv[i] * det;
        return r;
    }

    // View-matrix LookAt (right-handed, GL-convention). eye, target, up
    // в world-space; камера смотрит из eye в target, up задаёт вертикаль.
    // Эквивалент GLM::lookAt - совместима с Mat4::Perspective.
    static Mat4 LookAt(Vec3 eye, Vec3 target, Vec3 up) {
        Vec3 f = Normalize(target - eye);          // forward (in -Z направлении после view)
        Vec3 s = Normalize(Cross(f, up));          // right
        Vec3 u = Cross(s, f);                       // true up

        Mat4 r;
        r(0, 0) =  s.x; r(1, 0) =  s.y; r(2, 0) =  s.z;
        r(0, 1) =  u.x; r(1, 1) =  u.y; r(2, 1) =  u.z;
        r(0, 2) = -f.x; r(1, 2) = -f.y; r(2, 2) = -f.z;
        r(3, 0) = -Dot(s, eye);
        r(3, 1) = -Dot(u, eye);
        r(3, 2) =  Dot(f, eye);
        return r;
    }
};

} // namespace Fire2D::Math
