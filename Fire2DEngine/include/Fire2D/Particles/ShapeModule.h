#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>

namespace Fire2D::Particles {

// EmitterShape — форма области спавна частиц (в локальном пространстве
// emitter'а; mult'ится на gameObject->transform.position()).
enum class EmitterShape : uint8_t {
    Point  = 0,
    Circle = 1,    // равномерно внутри disk радиуса
    Box    = 2,    // равномерно внутри AABB halfSize
    Cone   = 3,    // arc-spawn — точка + угловой разброс направления
};

struct ShapeModule {
    EmitterShape shape = EmitterShape::Point;
    // Circle:
    float        radius = 1.0f;
    // Box:
    Math::Vec2   halfSize = { 1.0f, 1.0f };
    // Cone:
    float        coneAngle     = 0.5f;     // half-arc, радианы
    float        coneDirection = 1.5708f;  // π/2 = вверх
};

} // namespace Fire2D::Particles
