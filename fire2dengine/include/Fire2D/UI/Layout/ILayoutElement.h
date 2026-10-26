#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::UI {

// Unity-style ILayoutElement. Любая сущность UI (LayoutGroup, Text, Image,
// пользовательский Component) может имплементировать этот интерфейс и
// сообщать свой "натуральный preferred размер". ContentSizeFitter и
// будущие layout-системы читают только через эту абстракцию - не знают
// про конкретные классы.
//
// Реализуется обычно через множественное наследование:
//   class HorizontalLayoutGroup : public LayoutGroup, public ILayoutElement {
//       Math::Vec2 PreferredSize() const override;
//   };
class FIRE2D_EXPORT ILayoutElement {
public:
    virtual ~ILayoutElement() = default;

    // Natural preferred size в canvas-pixel'ах. Для LayoutGroup учитывает
    // padding/spacing и sizeDelta детей. Для Text - измеренный размер
    // выпеченного текста. Для Image - размер текстуры (или uvRect-area).
    virtual Math::Vec2 PreferredSize() const = 0;
};

} // namespace Fire2D::UI
