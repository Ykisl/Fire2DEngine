#pragma once

namespace Fire2D {

// Render-time interpolation mode для physics-driven bodies (Rigidbody2D /
// KinematicBody2D). Аналог Unity `Rigidbody2D.interpolation`.
//
//   • None — render использует текущую позицию тела (без задержки, но
//     при variable display rate возможна "ступенька" между fixed step'ами).
//     Default для Rigidbody2D (как в Unity).
//
//   • Interpolate — engine хранит prev/cur позицию на fixed-step boundary,
//     render лерпит между ними по accumulator alpha → плавное движение
//     даже когда compute-dt варьирует. Цена: 1-step input lag (~16мс при
//     60Hz fixed). Default для KinematicBody2D (типичный use case —
//     player platformer хочет smooth motion).
//
// Под капотом обе настройки выставляют `gameObject->transform.interpolated`
// в OnAttach. Если меняешь enum в runtime — также обнови
// `transform.interpolated` руками (или вызови SetInterpolation на body).
enum class BodyInterpolation {
    None,
    Interpolate,
};

} // namespace Fire2D
