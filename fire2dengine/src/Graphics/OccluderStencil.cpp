#include "Fire2D/Graphics/OccluderStencil.h"

namespace Fire2D::Graphics {

const RHI::StencilState& OccluderStencilWrite() {
    static const RHI::StencilState s = [] {
        RHI::StencilState ss;
        ss.enabled   = true;
        ss.readMask  = 0xFF;
        ss.writeMask = kPostFxOccluderBit;   // пишем только бит 0
        ss.reference = 1;
        RHI::StencilFaceOps ops;
        ops.compare     = RHI::CompareOp::Always;
        ops.failOp      = RHI::StencilOp::Keep;
        ops.depthFailOp = RHI::StencilOp::Replace;  // depth-rejected окклюдер всё равно метит
        ops.passOp      = RHI::StencilOp::Replace;
        ss.front = ops;
        ss.back  = ops;
        return ss;
    }();
    return s;
}

const RHI::StencilState& OccluderStencilTest() {
    static const RHI::StencilState s = [] {
        RHI::StencilState ss;
        ss.enabled   = true;
        ss.readMask  = kPostFxOccluderBit;   // тестируем только бит 0
        ss.writeMask = 0;                     // резолв ничего не пишет в stencil
        ss.reference = 1;
        RHI::StencilFaceOps ops;
        ops.compare     = RHI::CompareOp::Equal;
        ops.failOp      = RHI::StencilOp::Keep;
        ops.depthFailOp = RHI::StencilOp::Keep;
        ops.passOp      = RHI::StencilOp::Keep;
        ss.front = ops;
        ss.back  = ops;
        return ss;
    }();
    return s;
}

const RHI::StencilState& StencilDisabled() {
    static const RHI::StencilState s{};   // enabled=false по умолчанию
    return s;
}

} // namespace Fire2D::Graphics
