#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Fire2D {

class Collider;

// Spatial hash для broadphase. Колайдер вставляется во все cells, которые
// перекрывает его world-AABB. ForEachPair возвращает каждую кандидатную
// пару РОВНО ОДИН РАЗ (дубликаты из пересечения по нескольким cells
// отсекаются через unordered_set).
//
// API:
//   grid.Clear();
//   for each collider c: grid.Insert(c, c->GetBounds());
//   grid.ForEachPair([](Collider* a, Collider* b) { ... });
//   grid.Query(queryRect, out);
//
// Cell size: либо фиксированный через SetCellSize(s) - auto отключается;
// либо авто (по умолчанию) - RecomputeCellSize(bounds) пересчитывает по
// среднему макс-side AABB × 2.
class FIRE2D_EXPORT UniformGrid {
public:
    void Clear();

    void Insert(Collider* c, Math::Rect worldAABB);

    // Уникальные кандидаты-пары. cb: void(Collider* a, Collider* b).
    // a и b упорядочены: a < b (по указателю).
    template<typename F>
    void ForEachPair(F&& cb) const;

    // Все колайдеры, чьи cells пересекают queryAABB. Без дубликатов.
    void Query(Math::Rect queryAABB, std::vector<Collider*>& out) const;

    float CellSize() const { return m_CellSize; }
    void  SetCellSize(float s);            // > 0, отключает auto
    bool  IsAutoSize()      const { return m_Auto; }
    void  SetAutoSize(bool on)    { m_Auto = on; }

    // Пересчёт cell size по списку bounds. Вызывается PhysicsWorld'ом
    // если IsAutoSize() и есть достаточно объектов. Без эффекта если auto=false.
    void RecomputeCellSize(const std::vector<Math::Rect>& bounds);

    std::size_t CellCount() const { return m_Cells.size(); }

private:
    static int64_t PackKey(int32_t x, int32_t y) {
        return (int64_t(uint32_t(y)) << 32) | uint32_t(x);
    }
    int32_t CellCoord(float v) const;

    bool  m_Auto        = true;
    float m_CellSize    = 2.0f;
    float m_InvCellSize = 0.5f;

    std::unordered_map<int64_t, std::vector<Collider*>> m_Cells;

    // Переиспользуемый scratch для дедупа пар. clear() сохраняет capacity.
    // mutable - ForEachPair логически const, изменяет только служебное поле.
    mutable std::unordered_set<uint64_t> m_PairScratch;
};

// Inline template impl --------------------------------------------------------

template<typename F>
void UniformGrid::ForEachPair(F&& cb) const {
    m_PairScratch.clear();

    for (const auto& [key, bucket] : m_Cells) {
        const std::size_t n = bucket.size();
        for (std::size_t i = 0; i + 1 < n; ++i) {
            Collider* a = bucket[i];
            for (std::size_t j = i + 1; j < n; ++j) {
                Collider* b = bucket[j];
                // Упорядочиваем по указателю - стабильный ключ независимо от
                // того, в какой cell они встретились.
                Collider* lo = a;
                Collider* hi = b;
                if (lo > hi) std::swap(lo, hi);

                // 64-bit смесь двух указателей.
                const uint64_t pa = reinterpret_cast<uintptr_t>(lo);
                const uint64_t pb = reinterpret_cast<uintptr_t>(hi);
                const uint64_t pk = (pa * 0x9E3779B97F4A7C15ull) ^ pb;

                if (!m_PairScratch.insert(pk).second) continue;
                cb(lo, hi);
            }
        }
    }
}

} // namespace Fire2D
