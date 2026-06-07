#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Layout/LayoutGroup.h"

#include <cstdint>

namespace Fire2D::UI {

// Раскладывает детей в строку слева-направо, сверху прижатие к top.
// Использует sizeDelta каждого ребёнка как его "натуральный" размер
// (не override'ит). Вертикально центрирует по interior-area.
//
// alignment — горизонтальное выравнивание блока детей внутри container'а:
// Left = pack от левого края, Center = центрирован, Right = от правого.
class FIRE2D_EXPORT HorizontalLayoutGroup : public LayoutGroup {
public:
    enum class HAlign : uint8_t { Left, Center, Right };
    enum class VAlign : uint8_t { Top, Middle, Bottom };

    HAlign hAlign = HAlign::Left;
    VAlign vAlign = VAlign::Middle;

    Math::Vec2 PreferredSize() const override;

protected:
    void Layout() override;
};

} // namespace Fire2D::UI
