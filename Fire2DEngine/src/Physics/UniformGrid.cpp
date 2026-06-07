#include "Fire2D/Physics/UniformGrid.h"

#include "Fire2D/Physics/Collider.h"

#include <cmath>
#include <unordered_set>

namespace Fire2D {

void UniformGrid::Clear() {
    // Освобождаем bucket'ы, но capacity m_Cells оставляем — на следующий
    // кадр большая часть тех же ключей и вернётся, аллокации не нужны.
    for (auto& [key, bucket] : m_Cells) bucket.clear();
}

int32_t UniformGrid::CellCoord(float v) const {
    return static_cast<int32_t>(std::floor(v * m_InvCellSize));
}

void UniformGrid::SetCellSize(float s) {
    if (s <= 0.0f) return;
    m_CellSize    = s;
    m_InvCellSize = 1.0f / s;
    m_Auto        = false;
    // Перехеширование при смене cell size — старые ключи невалидны.
    m_Cells.clear();
}

void UniformGrid::Insert(Collider* c, Math::Rect aabb) {
    if (!c) return;
    const int32_t x0 = CellCoord(aabb.Left());
    const int32_t x1 = CellCoord(aabb.Right());
    const int32_t y0 = CellCoord(aabb.Bottom());
    const int32_t y1 = CellCoord(aabb.Top());

    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            m_Cells[PackKey(x, y)].push_back(c);
        }
    }
}

void UniformGrid::Query(Math::Rect q, std::vector<Collider*>& out) const {
    const int32_t x0 = CellCoord(q.Left());
    const int32_t x1 = CellCoord(q.Right());
    const int32_t y0 = CellCoord(q.Bottom());
    const int32_t y1 = CellCoord(q.Top());

    // Локальный dedup — большой коллайдер попадает в несколько cells.
    std::unordered_set<Collider*> seen;
    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            auto it = m_Cells.find(PackKey(x, y));
            if (it == m_Cells.end()) continue;
            for (Collider* c : it->second) {
                if (seen.insert(c).second) out.push_back(c);
            }
        }
    }
}

void UniformGrid::RecomputeCellSize(const std::vector<Math::Rect>& bounds) {
    if (!m_Auto || bounds.empty()) return;

    // Средний max-side AABB — характерный размер коллайдера. Cell size = 2×
    // — типичный объект попадает максимум в 2×2 cells, баланс между плотностью
    // bucket'ов и количеством cells, в которые надо вставить.
    double sum = 0.0;
    for (const auto& b : bounds) {
        const float s = std::max(b.width, b.height);
        sum += s;
    }
    const float avgSide = static_cast<float>(sum / bounds.size());
    float target = avgSide * 2.0f;
    if (target < 0.1f)  target = 0.1f;   // защита от вырожденных AABB
    if (target > 1.0e4f) target = 1.0e4f;

    // Не пересчитываем если изменение незначительное (< 25%) — иначе
    // m_Cells.clear() каждый кадр.
    const float ratio = target / m_CellSize;
    if (ratio > 0.75f && ratio < 1.33f) return;

    m_CellSize    = target;
    m_InvCellSize = 1.0f / target;
    m_Cells.clear();
}

} // namespace Fire2D
