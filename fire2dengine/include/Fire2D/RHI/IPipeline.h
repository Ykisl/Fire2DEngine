#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"

namespace Fire2D::RHI {

class FIRE2D_EXPORT IPipeline {
public:
    virtual ~IPipeline() = default;
    virtual PrimitiveType Primitive() const = 0;
};

} // namespace Fire2D::RHI
