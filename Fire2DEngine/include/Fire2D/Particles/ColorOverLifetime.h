#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Particles/ParticleGradient.h"

namespace Fire2D::Particles {

// Color-over-lifetime: gradient по age/lifetime. Финальный цвет =
// startColor * gradient.Evaluate(t). Если gradient пуст — identity (white).
struct ColorOverLifetime {
    bool             enabled  = false;
    ParticleGradient gradient = ParticleGradient::Constant(Fire2D::Color::White());
};

} // namespace Fire2D::Particles
