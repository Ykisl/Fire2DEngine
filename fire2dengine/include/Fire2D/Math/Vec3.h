#pragma once
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::Math {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float s) : x(s), y(s), z(s) {}
    // 3-arg ctor - z обязательный (без default). Это намеренно: brace-init
    // {x, y} НЕ должен матчиться на Vec3 (иначе SetPosition({x,y}) становится
    // двусмысленным между Vec2 и Vec3 overload). Хочешь Vec3 с z=0 - пиши
    // Vec3{x, y, 0.0f} явно.
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    // Vec2 -> Vec3 EXPLICIT (z=0 default). НЕ implicit намеренно: иначе
    // SetPosition({x, y}) становился бы двусмысленным (Vec2(float s) broadcast
    // + Vec3(Vec2, float) дают двушаговое неявное преобразование). Пиши
    //   Vec3 v{myVec2};   // или
    //   transform.SetPosition(Vec3{myVec2});
    explicit constexpr Vec3(Vec2 xy, float z_ = 0.0f) : x(xy.x), y(xy.y), z(z_) {}

    constexpr Vec2 XY() const { return { x, y }; }

    constexpr Vec3 operator-() const { return { -x, -y, -z }; }
    constexpr Vec3 operator+(Vec3 b) const { return { x + b.x, y + b.y, z + b.z }; }
    constexpr Vec3 operator-(Vec3 b) const { return { x - b.x, y - b.y, z - b.z }; }
    constexpr Vec3 operator*(Vec3 b) const { return { x * b.x, y * b.y, z * b.z }; }
    constexpr Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }
    constexpr Vec3 operator/(float s) const { return { x / s, y / s, z / s }; }

    Vec3& operator+=(Vec3 b) { x += b.x; y += b.y; z += b.z; return *this; }
    Vec3& operator-=(Vec3 b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }

    constexpr bool operator==(Vec3 b) const { return x == b.x && y == b.y && z == b.z; }

    float*       Data()       { return &x; }
    const float* Data() const { return &x; }
};

constexpr Vec3 operator*(float s, Vec3 v) { return v * s; }

inline constexpr float Dot(Vec3 a, Vec3 b)   { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline constexpr Vec3  Cross(Vec3 a, Vec3 b) {
    return { a.y * b.z - a.z * b.y,
             a.z * b.x - a.x * b.z,
             a.x * b.y - a.y * b.x };
}
inline constexpr float LengthSq(Vec3 v) { return Dot(v, v); }
inline           float Length(Vec3 v)   { return std::sqrt(LengthSq(v)); }
inline           Vec3  Normalize(Vec3 v){ float l = Length(v); return l > 0.0f ? v / l : v; }
// Проекция v на плоскость с нормалью planeNormal (Unity Vector3.ProjectOnPlane):
// нормаль не обязана быть единичной; нулевая - v как есть.
inline constexpr Vec3 ProjectOnPlane(Vec3 v, Vec3 planeNormal) {
    const float sqrMag = Dot(planeNormal, planeNormal);
    return sqrMag > 0.0f ? v - planeNormal * (Dot(v, planeNormal) / sqrMag) : v;
}

// --- Vec2(Vec3) implicit slice -----------------------------------------------
// Defined here because Vec3 must be complete. Forward-declared in Vec2.h.
inline Vec2::Vec2(const Vec3& v) : x(v.x), y(v.y) {}

} // namespace Fire2D::Math
