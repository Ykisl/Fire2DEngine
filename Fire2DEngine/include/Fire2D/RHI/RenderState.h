#pragma once

#include "Fire2D/RHI/BlendState.h"
#include "Fire2D/RHI/CullState.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/StencilState.h"

namespace Fire2D::RHI {

// Агрегат всех «фиксированных» стадий рендер-пайплайна. В .shader-файле
// один Pass-блок мапится в одну такую структуру; на стороне GL/Vulkan/Metal
// её можно применять целиком в BindPipeline().
struct RenderState {
    BlendState   blend;
    CullState    cull;
    DepthState   depth;
    StencilState stencil;
};

} // namespace Fire2D::RHI
