#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Layout/LayoutGroup.h"

#include <cstdint>

namespace Fire2D::UI {

// Раскладывает детей в столбец сверху-вниз. Использует sizeDelta каждого
// ребёнка как его "натуральный" размер. Горизонтально центрирует по
// interior-area.
class FIRE2D_EXPORT VerticalLayoutGroup : public LayoutGroup {
public:
    enum class HAlign : uint8_t { Left, Center, Right };
    enum class VAlign : uint8_t { Top, Middle, Bottom };

    HAlign hAlign = HAlign::Center;
    VAlign vAlign = VAlign::Top;

    Math::Vec2 PreferredSize() const override;

protected:
    void Layout() override;
};

} // namespace Fire2D::UI
