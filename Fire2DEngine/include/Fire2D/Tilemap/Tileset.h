#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Tilemap/TileBehavior.h"
#include "Fire2D/Tilemap/TileShape.h"

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace Fire2D {
using namespace Math;

// TileId = 0 зарезервирован как "пустая клетка". Типы тайлов — 1..65535.
using TileId = uint16_t;

// Метаданные одного типа тайла: как его рисовать, свойства, поведение.
// customFlags — произвольные биты для игровой логики (например: bit 0 = lethal,
// bit 1 = climbable, bit 2 = collectible). Расшифровку делает игра.
struct FIRE2D_EXPORT TileDef {
    Rect uvRect      { 0.0f, 0.0f, 1.0f, 1.0f };   // UV в атласе tileset->atlas
    bool solid       = false;                       // учитывается в IsSolid/OverlapSolidTiles
    // Collision-форма solid-тайла (Box / Slope*). Влияет только на contact
    // generation (Collect*Contacts → Sweep*/MoveCapsule); рендер не трогает.
    TileShape shape  = TileShape::Box;
    // One-way платформа (jump-through): solid ТОЛЬКО сверху - тело
    // приземляется и стоит на верхней грани, но проходит сквозь снизу и
    // с боков. Контакт эмитится лишь когда тело начало move выше верха
    // тайла (см. oneWayRefBottom в Collect*Contacts). v1: только верхняя
    // грань box-тайла (shape игнорируется для oneWay); рейкасты проходят
    // насквозь; динамические Rigidbody2D проваливаются (kinematic-путь -
    // основной потребитель). Drop-through через KinematicBody2D::
    // DropThroughOneWay() / ignoreOneWay.
    bool oneWay      = false;
    uint32_t customFlags = 0;
    std::shared_ptr<TileBehavior> behavior;         // nullptr — нет логики
};

// Tileset — атлас текстур + таблица TileId -> TileDef.
class FIRE2D_EXPORT Tileset {
public:
    std::shared_ptr<Graphics::Texture> atlas;
    float tileSize = 1.0f; // размер одного тайла в мировых единицах

    // Зарегистрировать тип тайла с готовым def.
    void Define(TileId id, TileDef def);

    // Shortcut: регистрация с UV из пиксельной сетки атласа.
    // col, row — позиция тайла в атласе (индекс), tileSizePx — размер тайла в пикселях.
    // Атлас должен быть установлен ДО вызова (используется размер в пикселях).
    void DefineFromGrid(TileId id, int col, int row, int tileSizePx,
                        bool solid = false,
                        std::shared_ptr<TileBehavior> behavior = nullptr,
                        uint32_t customFlags = 0,
                        TileShape shape = TileShape::Box,
                        bool oneWay = false);

    // Получить def. nullptr если id не зарегистрирован.
    const TileDef* Get(TileId id) const;

    std::size_t Count() const { return m_Defs.size(); }

private:
    std::unordered_map<TileId, TileDef> m_Defs;
};

} // namespace Fire2D
