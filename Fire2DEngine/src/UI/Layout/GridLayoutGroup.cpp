#include "Fire2D/UI/Layout/GridLayoutGroup.h"
#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <vector>

namespace Fire2D::UI {

Math::Vec2 GridLayoutGroup::PreferredSize() const {
    // Считаем количество детей.
    int n = 0;
    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (c->GetComponent<RectTransform>()) ++n;
    }
    if (n == 0) {
        return { padding.left + padding.right, padding.top + padding.bottom };
    }

    // Резолвим число колонок: для PreferredSize в режиме Flexible считаем
    // что все дети в одной строке (нам неоткуда взять "доступную ширину"
    // т.к. её и хотим узнать).
    int cols = 1;
    switch (constraint) {
        case Constraint::Flexible:
            cols = n;
            break;
        case Constraint::FixedColumns:
            cols = std::max(1, constraintCount);
            break;
        case Constraint::FixedRows: {
            const int rows = std::max(1, constraintCount);
            cols = std::max(1, (n + rows - 1) / rows);
            break;
        }
    }
    const int rows = (n + cols - 1) / cols;

    const float w = padding.left + (float)cols * cellSize.x
                  + (float)std::max(0, cols - 1) * spacingXY.x
                  + padding.right;
    const float h = padding.top  + (float)rows * cellSize.y
                  + (float)std::max(0, rows - 1) * spacingXY.y
                  + padding.bottom;
    return { w, h };
}

void GridLayoutGroup::Layout() {
    auto* rt = GetComponent<RectTransform>();
    if (!rt) return;

    const auto rect = rt->GetRect();
    const float innerW = rect.width  - padding.left - padding.right;
    const float innerH = rect.height - padding.top  - padding.bottom;
    if (innerW <= 0.0f || innerH <= 0.0f) return;
    if (cellSize.x <= 0.0f || cellSize.y <= 0.0f) return;

    std::vector<RectTransform*> kids;
    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (auto* k = c->GetComponent<RectTransform>()) kids.push_back(k);
    }
    if (kids.empty()) return;

    // Определяем число колонок.
    int cols = 1;
    switch (constraint) {
        case Constraint::Flexible: {
            // (cell + spacing) * N - spacing <= innerW
            // → N <= (innerW + spacing) / (cell + spacing)
            const float step = cellSize.x + spacingXY.x;
            if (step > 0.0f) {
                cols = std::max(1, (int)((innerW + spacingXY.x) / step));
            }
            break;
        }
        case Constraint::FixedColumns:
            cols = std::max(1, constraintCount);
            break;
        case Constraint::FixedRows: {
            const int rows = std::max(1, constraintCount);
            cols = std::max(1, (int)((kids.size() + rows - 1) / rows));
            break;
        }
    }

    for (size_t i = 0; i < kids.size(); ++i) {
        const int col = (int)i % cols;
        const int row = (int)i / cols;

        const float x = padding.left + (float)col * (cellSize.x + spacingXY.x);
        // Y-up: top edge anchored, спускаемся вниз → отрицательно.
        const float y = -padding.top - (float)row * (cellSize.y + spacingXY.y);

        auto* k = kids[i];
        // Grid override'ит sizeDelta: все клетки одного размера.
        k->sizeDelta        = cellSize;
        k->anchorMin        = { 0.0f, 1.0f };
        k->anchorMax        = { 0.0f, 1.0f };
        k->pivot            = { 0.0f, 1.0f };
        k->anchoredPosition = { x, y };
    }
}

} // namespace Fire2D::UI
