#pragma once

#include "Fire2D/Math/Constants.h"

namespace Fire2D::Math {

// Конвертация градус↔радиан. Используются Deg2Rad/Rad2Deg из Constants.h.
inline constexpr float Radians(float deg) { return deg * Deg2Rad; }
inline constexpr float Degrees(float rad) { return rad * Rad2Deg; }

// Скалярные утилиты. Шаблоны принимают любой арифметический тип; для Vec*
// существуют свои перегрузки в Vec2.h/Vec3.h/Vec4.h.
template<typename T>
inline constexpr T Min(T a, T b) { return a < b ? a : b; }

template<typename T>
inline constexpr T Max(T a, T b) { return a > b ? a : b; }

template<typename T>
inline constexpr T Clamp(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

template<typename T>
inline constexpr T Lerp(T a, T b, float t) {
    return a + (b - a) * t;
}

inline constexpr float Saturate(float v) { return Clamp(v, 0.0f, 1.0f); }

inline constexpr float SmoothStep(float edge0, float edge1, float x) {
    const float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace Fire2D::Math
