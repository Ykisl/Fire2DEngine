#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Particles/ParticleCurve.h"

namespace Fire2D::Particles {

// Size-over-lifetime: множитель размера по age/lifetime. Итоговый размер
// частицы = startSize × curve.Evaluate(t), где t = age/lifetime.
struct SizeOverLifetime {
    bool          enabled = false;
    ParticleCurve curve   = ParticleCurve::Constant(1.0f);
};

} // namespace Fire2D::Particles
