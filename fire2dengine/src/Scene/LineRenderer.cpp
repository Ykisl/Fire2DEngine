#include "Fire2D/Scene/LineRenderer.h"

#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/RenderContext.h"

#include <algorithm>

namespace Fire2D {
using namespace Math;

void LineRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || points.empty()) return;
    // Мировой line-batch (ctx.Lines() авто-флашит спрайты для painter-order).
    ctx.Lines().AddPolyline(points.data(), points.size(), color, thickness,
                            closed, join, miterLimit, roundSegments);
}

Math::Rect LineRenderer::WorldBounds() const {
    // points - world-space; AABB + полутолщина штриха. Пусто → degenerate Rect.
    if (points.empty()) return Math::Rect{};
    float minX = points[0].x, minY = points[0].y, maxX = minX, maxY = minY;
    for (const Vec2& p : points) {
        minX = std::min(minX, p.x); minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x); maxY = std::max(maxY, p.y);
    }
    const float pad = thickness * 0.5f;
    return Math::Rect{ minX - pad, minY - pad,
                       (maxX - minX) + 2.0f * pad, (maxY - minY) + 2.0f * pad };
}

} // namespace Fire2D
