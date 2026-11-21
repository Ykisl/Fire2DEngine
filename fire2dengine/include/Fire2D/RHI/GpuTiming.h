#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::RHI {

// Время отрезка кадра на GPU (IRenderDevice::BeginGpuTimer/EndGpuTimer):
// имя, вложенность (0 - верхний уровень) и длительность.
struct GpuTiming {
    std::string name;
    uint32_t    depth        = 0;
    double      milliseconds = 0.0;
};

} // namespace Fire2D::RHI
