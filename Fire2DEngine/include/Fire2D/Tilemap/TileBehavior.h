#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D {

class Tilemap;
class GameObject;

// TileBehavior — базовый класс для per-tile-type логики.
// Один экземпляр на тип тайла — делится между всеми клетками этого типа
// (Flyweight). Если нужен per-tile state — храни его отдельно в игровом коде
// (например: std::unordered_map<std::pair<int,int>, bool> чтобы помечать
// собранные монеты).
//
// Пример:
//   class SpikeBehavior : public TileBehavior {
//       void OnEnter(Tilemap& m, int tx, int ty, GameObject* other) override {
//           if (auto* p = dynamic_cast<Player*>(other)) p->Kill();
//       }
//   };
//   tileset->Define(TILE_SPIKE, {..., .behavior = std::make_shared<SpikeBehavior>()});
//
// События вызываются игровым кодом через Tilemap::Notify* — Tilemap сам
// не отслеживает движущиеся объекты (это работа игры).
class FIRE2D_EXPORT TileBehavior {
public:
    virtual ~TileBehavior() = default;

    // other вошёл/вышел/остаётся в клетке (tx, ty) этого типа.
    virtual void OnEnter(Tilemap& map, int tx, int ty, GameObject* other) {
        (void)map; (void)tx; (void)ty; (void)other;
    }
    virtual void OnExit(Tilemap& map, int tx, int ty, GameObject* other) {
        (void)map; (void)tx; (void)ty; (void)other;
    }
    virtual void OnStay(Tilemap& map, int tx, int ty, GameObject* other) {
        (void)map; (void)tx; (void)ty; (void)other;
    }

    // Каждый кадр, для каждой клетки этого типа. Дорого при большой карте —
    // если не нужно, не переопределяй.
    virtual void OnTileUpdate(Tilemap& map, int tx, int ty, float dt) {
        (void)map; (void)tx; (void)ty; (void)dt;
    }

    // Если true — движок будет звать OnTileUpdate каждый кадр.
    // Default false — экономим обход карты.
    virtual bool WantsTick() const { return false; }
};

} // namespace Fire2D
