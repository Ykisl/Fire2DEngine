#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/UI/GraphicContext.h"

namespace Fire2D::UI {

class RectTransform;

// Базовый Component для всего, что Canvas умеет рисовать (Image, Text, и
// будущие RawImage / Slider fill / etc). Аналог Unity uGUI Graphic.
//
// RectTransform + Graphic - два независимых компонента на GameObject'е:
// первый задаёт прямоугольник, второй - что и как туда нарисовать.
// Canvas обходит дерево, для каждого узла ищет Graphic и вызывает Render.
class FIRE2D_EXPORT Graphic : public Behaviour {
public:
    // `enabled` поле и IsEnabled() override - из Behaviour. Canvas::RenderNode
    // пропускает Graphic с enabled == false (раньше поле было dead code).

    // Положить меш в подходящий батч контекста (ctx.Sprites() / ctx.Text() -
    // медиация сохраняет painter-порядок, см. GraphicContext). rt уже найден Canvas'ом и
    // даёт final-rect/rotation/pivot/scale в canvas-pixel space.
    virtual void Render(RectTransform& rt, GraphicContext& ctx) = 0;

protected:
    Graphic() = default;
};

} // namespace Fire2D::UI
