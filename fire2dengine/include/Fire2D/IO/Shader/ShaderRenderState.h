#pragma once

#include "Fire2D/RHI/RenderState.h"

#include <optional>

namespace Fire2D::IO {

// Фиксированные стадии pass'а как записаны в .shader (blend / cull / zwrite /
// ztest / stencil). Не заданное автором остаётся пустым - устройство берёт своё
// значение по умолчанию (ToRenderState).
struct ShaderRenderState {
    RHI::BlendState               blend;                       // enabled = false - без смешивания
    RHI::CullMode                 cull = RHI::CullMode::Off;
    std::optional<bool>           depthWrite;                  // ZWrite; нет - запись включена
    std::optional<RHI::CompareOp> depthTest;                   // ZTest; нет - тест выключен
    RHI::StencilState             stencil;                     // enabled = false - без stencil'а; back = front

    RHI::RenderState ToRenderState() const {
        RHI::RenderState s;
        s.blend     = blend;
        s.cull.mode = cull;
        if (depthWrite) s.depth.writeEnabled = *depthWrite;
        if (depthTest) {
            s.depth.testEnabled = true;
            s.depth.compare     = *depthTest;
        }
        s.stencil = stencil;
        return s;
    }
};

} // namespace Fire2D::IO
