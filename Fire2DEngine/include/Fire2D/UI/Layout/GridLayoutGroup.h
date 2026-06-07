#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/UI/Layout/LayoutGroup.h"

#include <cstdint>

namespace Fire2D::UI {

// Раскладывает детей в сетку, слева-направо построчно. В отличие от
// H/V layout, **override'ит** sizeDelta каждого ребёнка на cellSize,
// чтобы клетки были одинаковыми. spacing — Vec2 (отдельно X и Y).
//
// constraint позволяет фиксировать количество колонок или строк; в режиме
// `Flexible` количество колонок вычисляется автоматически по ширине
// container'а (как `Grid Layout Group / Flexible` в Unity).
class FIRE2D_EXPORT GridLayoutGroup : public LayoutGroup {
public:
    Math::Vec2 cellSize  = { 100.0f, 100.0f };
    Math::Vec2 spacingXY = { 0.0f, 0.0f };   // отдельный spacing для grid

    enum class Constraint : uint8_t {
        Flexible,    // авто-вычисление количества колонок
        FixedColumns,
        FixedRows,
    };
    Constraint constraint      = Constraint::Flexible;
    int        constraintCount = 3;

    Math::Vec2 PreferredSize() const override;

protected:
    void Layout() override;
};

} // namespace Fire2D::UI
