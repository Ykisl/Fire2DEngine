#include "Fire2D/Tilemap/Tileset.h"

namespace Fire2D {

void Tileset::Define(TileId id, TileDef def) {
    m_Defs[id] = std::move(def);
}

void Tileset::DefineFromGrid(TileId id, int col, int row, int tileSizePx,
                             bool solid,
                             std::shared_ptr<TileBehavior> behavior,
                             uint32_t customFlags,
                             TileShape shape,
                             bool oneWay)
{
    TileDef def;
    def.solid        = solid;
    def.shape        = shape;
    def.oneWay       = oneWay;
    def.customFlags  = customFlags;
    def.behavior     = std::move(behavior);

    if (atlas) {
        const float w  = static_cast<float>(atlas->Width());
        const float h  = static_cast<float>(atlas->Height());
        const float tw = static_cast<float>(tileSizePx);

        // Half-texel inset: сдвигаем UV-границы внутрь на 0.5 пикселя с каждой
        // стороны. Без этого на краях тайлов появляются артефакты — floating-point
        // при движении камеры иногда округляет UV в соседний texel атласа
        // и "протекает" цвет соседнего тайла. С инсетом границы гарантированно
        // внутри нужной клетки. Теряем 1 пиксель на ширину (на 16px — неощутимо).
        const float du = 0.5f / w;
        const float dv = 0.5f / h;
        def.uvRect = {
            col * tw / w + du,
            row * tw / h + dv,
            tw / w - 2.0f * du,
            tw / h - 2.0f * dv
        };
    }
    m_Defs[id] = std::move(def);
}

const TileDef* Tileset::Get(TileId id) const {
    auto it = m_Defs.find(id);
    return it == m_Defs.end() ? nullptr : &it->second;
}

} // namespace Fire2D
