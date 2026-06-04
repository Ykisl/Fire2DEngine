#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"

namespace Fire2D::RHI {

// Скомпилированный (или принятый «как есть» в виде bytecode) шейдер.
// Времена жизни и владение — std::unique_ptr, потребитель держит указатель
// до удаления всех Pipeline, которые его используют.
class FIRE2D_EXPORT IShader {
public:
    virtual ~IShader() = default;
    virtual ShaderStage  Stage()  const = 0;
    virtual ShaderFormat Format() const = 0;
};

} // namespace Fire2D::RHI
