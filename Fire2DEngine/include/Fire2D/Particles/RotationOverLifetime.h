#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Particles/ParticleCurve.h"

namespace Fire2D::Particles {

// Rotation-over-lifetime: добавочная angular velocity (rad/s) поверх
// per-particle angularVel. Curve eval'ится по t = age/lifetime.
struct RotationOverLifetime {
    bool          enabled    = false;
    ParticleCurve angularVel = ParticleCurve::Constant(0.0f);
};

} // namespace Fire2D::Particles
