#pragma once

namespace Fire2D {

// Render-time interpolation mode для physics-driven bodies (Rigidbody2D /
// KinematicBody2D). Аналог Unity `Rigidbody2D.interpolation`.
//
//   • None — render использует текущую позицию тела (без задержки, но
//     при variable display rate возможна "ступенька" между fixed step'ами).
//     Default для Rigidbody2D (как в Unity).
//
//   • Interpolate — body хранит prev-snapshot позиции на fixed-step boundary
//     (`Body2D::SnapshotPreStep`), render лерпит prev→current по accumulator
//     alpha → плавное движение даже когда display rate не кратен fixed rate.
//     Цена: 1 fixed-step input lag (~20мс при 50Hz fixed). Default для
//     KinematicBody2D (типичный use case — platformer-персонаж хочет
//     smooth motion).
//
// Механизм: `Body2D::RenderPositionOverride/RenderRotationOverride`
// (virtuals из Component) возвращают lerp(prev, current, alpha) когда mode ==
// Interpolate. `GameObject::RenderPosition(alpha)` собирает результат через
// polymorphic dispatch, Scene::Render подаёт его в SpriteBatch. Поле
// `Body2D::interpolation` можно переключать в любой момент — оно читается
// каждый рендер, без дополнительной регистрации.
enum class BodyInterpolation {
    None,
    Interpolate,
};

} // namespace Fire2D
