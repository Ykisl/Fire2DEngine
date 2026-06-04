#pragma once
#include "Fire2D/Math/Vec3.h"

namespace Fire2D::Math {

struct Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;

    constexpr Vec4() = default;
    constexpr Vec4(float s) : x(s), y(s), z(s), w(s) {}
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(Vec3 xyz, float w_) : x(xyz.x), y(xyz.y), z(xyz.z), w(w_) {}
    constexpr Vec4(Vec2 xy, float z_, float w_) : x(xy.x), y(xy.y), z(z_), w(w_) {}

    constexpr Vec2 XY()  const { return { x, y }; }
    constexpr Vec3 XYZ() const { return { x, y, z }; }

    constexpr Vec4 operator+(Vec4 b) const { return { x + b.x, y + b.y, z + b.z, w + b.w }; }
    constexpr Vec4 operator-(Vec4 b) const { return { x - b.x, y - b.y, z - b.z, w - b.w }; }
    constexpr Vec4 operator*(float s) const { return { x * s, y * s, z * s, w * s }; }

    constexpr bool operator==(Vec4 b) const { return x == b.x && y == b.y && z == b.z && w == b.w; }

    float*       Data()       { return &x; }
    const float* Data() const { return &x; }
};

inline constexpr float Dot(Vec4 a, Vec4 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

} // namespace Fire2D::Math
