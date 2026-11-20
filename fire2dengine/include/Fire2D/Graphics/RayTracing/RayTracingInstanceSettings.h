#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Параметры экземпляра в RayTracingAccelerationStructure (Unity AddInstance).
struct RayTracingInstanceSettings {
    uint8_t  mask          = 0xFF;    // InstanceInclusionMask у TraceRay: какие лучи видят экземпляр
    uint32_t hitGroupIndex = 0;       // смещение записи в таблице hit-групп (свой closest-hit для стекла и т.п.)
    uint32_t id            = 0;       // InstanceID() в шейдере (24 бита)
    bool     doubleSided   = false;   // лучи с RAY_FLAG_CULL_BACK_FACING_TRIANGLES не отсекают обратную сторону
};

} // namespace Fire2D::Graphics
