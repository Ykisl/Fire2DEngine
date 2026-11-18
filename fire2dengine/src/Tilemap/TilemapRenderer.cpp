#include "Fire2D/Tilemap/TilemapRenderer.h"

#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Tilemap/Tilemap.h"

namespace Fire2D {

void TilemapRenderer::OnStart() {
    // gameObject валиден здесь (AddComponent ставит его ПОСЛЕ конструктора).
    // По построению компонент добавляется только в Tilemap, downcast безопасен.
    m_Map = static_cast<Tilemap*>(gameObject);
}

int TilemapRenderer::RenderQueue() const {
    // Дефолт 1000 (Unity Background, opaque-bucket): тайлмап рисуется ПЕРЕД
    // opaque-спрайтами (которые пишут depth).
    return material ? material->RenderQueue() : 1000;
}

std::optional<Math::Bounds> TilemapRenderer::WorldBounds() const {
    // Тайлы рисуются в плоскости z = 0 (Tilemap::DrawChunks) по занятым чанкам.
    // m_Map ставится в OnStart; до него - тот же downcast, что и в Render.
    const Tilemap* map = m_Map ? m_Map : static_cast<const Tilemap*>(gameObject);
    if (!map) return std::nullopt;
    const Math::Rect r = map->ComputeUsedBounds();
    if (r.width <= 0.0f || r.height <= 0.0f) {
        const Math::Vec3 p = map->transform.position();
        return Math::Bounds({ p.x, p.y, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    return Math::Bounds::FromMinMax({ r.x, r.y, 0.0f }, { r.x + r.width, r.y + r.height, 0.0f });
}

void TilemapRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled()) return;
    if (!m_Map) m_Map = static_cast<Tilemap*>(gameObject);  // на случай отсутствия OnStart
    if (!m_Map) return;
    ctx.FlushBatches();              // слить всё, отсортированное ДО тайлмапа
    m_Map->DrawChunks(ctx.camera);   // собственный atlas-батч тайлмапа
}

} // namespace Fire2D
