#include "Fire2D/Scene/LineRenderer.h"

#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Scene/GameObject.h"

#include <algorithm>

namespace Fire2D {
using namespace Math;

void LineRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || points.empty()) return;
    // Мировой line-batch (ctx.Lines() авто-флашит спрайты для painter-order).
    ctx.Lines().AddPolyline(points.data(), points.size(), color, thickness,
                            closed, join, miterLimit, roundSegments);
}

std::optional<Math::Bounds> LineRenderer::WorldBounds() const {
    // points - world-space, LineBatch кладёт их в плоскость z = 0. Пусто - точка
    // в позиции объекта (нечего рисовать).
    if (points.empty()) {
        if (!gameObject) return std::nullopt;
        const Vec3 p = gameObject->transform.position();
        return Math::Bounds({ p.x, p.y, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    float minX = points[0].x, minY = points[0].y, maxX = minX, maxY = minY;
    for (const Vec2& p : points) {
        minX = std::min(minX, p.x); minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x); maxY = std::max(maxY, p.y);
    }
    const float pad = Graphics::LineStrokeOutset(thickness, join, miterLimit);
    return Math::Bounds::FromMinMax({ minX - pad, minY - pad, 0.0f }, { maxX + pad, maxY + pad, 0.0f });
}

} // namespace Fire2D
