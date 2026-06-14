#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"

namespace Fire2D::Particles {

// Стартовые параметры частицы - ranges для рандомизации на spawn'е.
// Min == Max → значение детерминированное; Min < Max → uniform random.
struct ParticleInitModule {
    // Lifetime, секунды.
    float lifetimeMin = 1.0f;
    float lifetimeMax = 1.0f;

    // Speed (величина velocity). Direction берётся из ShapeModule или
    // (для Point/Box) random направление если speedRandomDirection=true.
    float speedMin = 0.0f;
    float speedMax = 0.0f;
    bool  speedRandomDirection = true;

    // Size multiplier - итоговый размер = startSize × SizeOverLifetime.Eval(t).
    float sizeMin = 1.0f;
    float sizeMax = 1.0f;

    // Начальный поворот, радианы.
    float rotationMin = 0.0f;
    float rotationMax = 0.0f;

    // Per-particle angular velocity, rad/sec.
    float angularVelMin = 0.0f;
    float angularVelMax = 0.0f;

    // Per-particle starting color - multiplier на ColorOverLifetime gradient.
    Fire2D::Color colorMin = Fire2D::Color::White();
    Fire2D::Color colorMax = Fire2D::Color::White();
};

} // namespace Fire2D::Particles
