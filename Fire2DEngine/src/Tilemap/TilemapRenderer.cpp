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
    // opaque-спрайтами (которые пишут depth), повторяя прежний OnPreRender.
    return material ? material->RenderQueue() : 1000;
}

Math::Rect TilemapRenderer::WorldBounds() const {
    return m_Map ? m_Map->ComputeUsedBounds() : Math::Rect{};
}

void TilemapRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled()) return;
    if (!m_Map) m_Map = static_cast<Tilemap*>(gameObject);  // на случай отсутствия OnStart
    if (!m_Map) return;
    ctx.FlushBatches();              // слить всё, отсортированное ДО тайлмапа
    m_Map->DrawChunks(ctx.camera);   // собственный atlas-батч тайлмапа
}

} // namespace Fire2D
