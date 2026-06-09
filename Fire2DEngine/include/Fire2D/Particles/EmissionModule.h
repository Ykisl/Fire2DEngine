#pragma once

#include "Fire2D/Fire2DExport.h"

#include <vector>

namespace Fire2D::Particles {

// Burst — одноразовый spawn заданного count'а в момент `time` (от начала
// текущего duration-цикла). `probability` — шанс сработать (1.0 = всегда).
// `fired` — runtime-флаг, обнуляется при loop-restart системы.
struct Burst {
    float time        = 0.0f;
    int   count       = 10;
    float probability = 1.0f;
    bool  fired       = false;
};

// EmissionModule — continuous rate (частиц/сек) + список bursts.
struct EmissionModule {
    bool               enabled       = true;
    float              ratePerSecond = 0.0f;
    std::vector<Burst> bursts;
};

} // namespace Fire2D::Particles
