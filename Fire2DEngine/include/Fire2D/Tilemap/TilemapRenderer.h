#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Renderer.h"

namespace Fire2D {

class Tilemap;

// Renderer-компонент тайлмапа (авто-добавляется в Tilemap). Не-батчируемый:
// Render(ctx) сперва FlushBatches() (дренит спрайты/линии, накопленные ДО его
// sort-позиции), затем рисует чанки собственным atlas-батчем тайлмапа.
//
// Дефолты подобраны так, чтобы повторить прежнюю семантику OnPreRender (тайлмап
// рисуется ПЕРВЫМ, под всем): RenderQueue 1000 (Unity Background → opaque-bucket,
// до opaque-спрайтов, которые пишут depth) + низкий sortingLayer. Игра может
// поднять layer/queue, чтобы положить тайлмап выше.
class FIRE2D_EXPORT TilemapRenderer : public Renderer {
public:
    // Фоновый слой по умолчанию: тайлмап позади обычных рендереров (layer 0).
    static constexpr int kBackgroundLayer = -1000;

    TilemapRenderer() { sortingLayer = kBackgroundLayer; }

    int        RenderQueue() const override;            // material ? q : 1000 (Background)
    Math::Rect WorldBounds() const override;            // map->ComputeUsedBounds()
    void       Render(Graphics::RenderContext& ctx) override;

    // gameObject валиден только ПОСЛЕ конструктора (AddComponent ставит его потом),
    // поэтому Tilemap* кешируем здесь, не в ctor.
    void OnStart() override;

private:
    Tilemap* m_Map = nullptr;
};

} // namespace Fire2D
