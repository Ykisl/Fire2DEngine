#pragma once

#include <string_view>

#include "Fire2D/RHI/PrimitiveType.h"
#include "Fire2D/RHI/VertexTypes.h"
#include "Fire2D/RHI/RenderState.h"

namespace Fire2D::RHI {

class IShader; // fwd

struct PipelineDesc {
    IShader*      vertex   = nullptr;
    IShader*      fragment = nullptr;
    VertexLayout  vertexLayout;
    PrimitiveType primitive = PrimitiveType::Triangles;
    RenderState   state;                     // blend + cull + depth + stencil
    std::string_view debugName = {};
};

} // namespace Fire2D::RHI
