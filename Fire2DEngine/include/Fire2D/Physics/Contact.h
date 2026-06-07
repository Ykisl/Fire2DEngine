#pragma once

#include "Fire2D/Math/Vec2.h"

namespace Fire2D {

class Collider;

// Описание точки контакта между двумя колайдерами. Используется при
// collision resolve и в OnCollisionEnter callback'е.
//
// normal направлен от a → b (от первого к второму). penetration > 0 = overlap'a
// глубина в мировых единицах; для resolve мы пушим объекты на penetration
// вдоль ±normal с учётом mass ratio.
struct Contact {
    Collider*  a           = nullptr;
    Collider*  b           = nullptr;
    Math::Vec2 normal      { 0.0f, 1.0f };  // unit-vector, a → b
    Math::Vec2 point       { 0.0f, 0.0f };  // approximate world contact point
    float      penetration = 0.0f;          // > 0 = overlap
};

} // namespace Fire2D
