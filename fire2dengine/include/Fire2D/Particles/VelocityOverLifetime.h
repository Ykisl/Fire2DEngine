#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Particles/ParticleCurve.h"

namespace Fire2D::Particles {

// Velocity-over-lifetime: постоянный force (или wind) + sin-wind oscillation
// + speed-curve. Применяется в Tick: velocity += force*dt + sin*dt, потом
// curve умножает текущую velocity.
struct VelocityOverLifetime {
    bool       enabled = false;

    // Постоянный force в world-space (acceleration, units/sec²).
    Math::Vec2 force = { 0, 0 };

    // Sinusoidal wind по X-оси: vel.x += sinAmp * sin(particle.seed + sinFreq * age).
    // Для падающих листьев - классика. 0 = выключено.
    float      sinAmplitude = 0.0f;
    float      sinFrequency = 1.0f;

    // Curve-множитель на |velocity| (1.0 = identity). Empty = 1.0 (no-op).
    ParticleCurve speedMultiplier;
};

} // namespace Fire2D::Particles
