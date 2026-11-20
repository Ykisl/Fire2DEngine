#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::RHI {

enum class AccelerationStructureLevel : uint8_t {
    Bottom,   // геометрия меша (BLAS)
    Top,      // экземпляры BLAS - сцена (TLAS)
};

// Ускоряющая структура трассировки лучей в видеопамяти. BLAS строится при
// создании (IRenderDevice::CreateBottomLevelAS) из буферов геометрии того
// момента; TLAS - каждым IRenderDevice::BuildTopLevelAS.
class FIRE2D_EXPORT IAccelerationStructure {
public:
    virtual ~IAccelerationStructure() = default;

    virtual AccelerationStructureLevel Level() const = 0;
    // Размер результата в видеопамяти, байт (без scratch-буфера).
    virtual uint64_t SizeInBytes() const = 0;
    // TLAS: экземпляров в последней сборке; BLAS: число геометрий.
    virtual uint32_t ElementCount() const = 0;
};

} // namespace Fire2D::RHI
