#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::RHI {

// Конвейер трассировки лучей (state object DXR + таблица шейдеров). Создаётся
// IRenderDevice::CreateRayTracingPipeline, запускается DispatchRays.
class FIRE2D_EXPORT IRayTracingPipeline {
public:
    virtual ~IRayTracingPipeline() = default;

    virtual uint32_t RayGenerationCount() const = 0;
    virtual uint32_t MissCount() const = 0;
    virtual uint32_t HitGroupCount() const = 0;
};

} // namespace Fire2D::RHI
