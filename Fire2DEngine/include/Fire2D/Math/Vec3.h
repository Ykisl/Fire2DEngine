#pragma once
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::Math {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float s) : x(s), y(s), z(s) {}
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    constexpr Vec3(Vec2 xy, float z_) : x(xy.x), y(xy.y), z(z_) {}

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

} // namespace Fire2D::Math
