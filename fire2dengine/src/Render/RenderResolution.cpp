#include "Fire2D/Render/RenderResolution.h"

#include <algorithm>

namespace Fire2D::Render {

RHI::Viewport ComputePresentViewport(uint32_t srcW, uint32_t srcH,
                                     uint32_t dstW, uint32_t dstH,
                                     PresentScaling scaling) {
    if (srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) return {};

    if (scaling == PresentScaling::Stretch)
        return { 0, 0, (int32_t)dstW, (int32_t)dstH };

    uint32_t w = 0;
    uint32_t h = 0;
    const uint32_t scale = std::min(dstW / srcW, dstH / srcH);
    if (scaling == PresentScaling::Integer && scale >= 1) {
        w = srcW * scale;
        h = srcH * scale;
    } else {
        // Fit: сторона, упирающаяся в окно, - во всю длину, другая по пропорции.
        if ((uint64_t)dstW * srcH <= (uint64_t)dstH * srcW) {
            w = dstW;
            h = std::max<uint32_t>(1, (uint32_t)((uint64_t)dstW * srcH / srcW));
        } else {
            h = dstH;
            w = std::max<uint32_t>(1, (uint32_t)((uint64_t)dstH * srcW / srcH));
        }
    }
    return { (int32_t)((dstW - w) / 2), (int32_t)((dstH - h) / 2), (int32_t)w, (int32_t)h };
}

} // namespace Fire2D::Render
