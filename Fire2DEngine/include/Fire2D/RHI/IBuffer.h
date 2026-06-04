#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"

namespace Fire2D::RHI {

class FIRE2D_EXPORT IBuffer {
public:
    virtual ~IBuffer() = default;

    virtual BufferUsage Usage() const = 0;
    virtual size_t      Size()  const = 0;

    // Обновление содержимого. offset+size не должно выходить за Size().
    virtual void Update(const void* data, size_t size, size_t offset = 0) = 0;
};

} // namespace Fire2D::RHI
