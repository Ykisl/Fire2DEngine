#pragma once

namespace Fire2D::Math {

// Математические константы. Float-precision — основной случай движка
// (GPU всё равно работает в float32, double-precision не нужен в 2D).
inline constexpr float Pi      = 3.14159265358979323846f;
inline constexpr float Tau     = 6.28318530717958647692f; // 2*Pi
inline constexpr float HalfPi  = Pi * 0.5f;
inline constexpr float Deg2Rad = Pi / 180.0f;
inline constexpr float Rad2Deg = 180.0f / Pi;

} // namespace Fire2D::Math
