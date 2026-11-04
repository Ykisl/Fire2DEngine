#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"

namespace Fire2D {

namespace Graphics { class SpriteBatch; }
class RectTransform;
class SDFTextBatch;

// Контекст рендера, который Canvas передаёт каждому Graphic. Содержит
// батчи для разных типов отрисовки - Graphic выбирает подходящий, кладёт
// туда свой меш и возвращается.
struct GraphicContext {
    Graphics::SpriteBatch* spriteBatch  = nullptr; // обычные текстуры (Image и т.п.)
    SDFTextBatch*          sdfTextBatch = nullptr; // SDF-text (per-vertex weight)
    // Пикселей экрана на единицу канваса (CanvasScaler scale). Пиксельные
    // шрифты по нему встают на пиксельную сетку. 0 - неизвестно.
    float                  pixelsPerUnit = 0.0f;
};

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

    // Положить меш в подходящий батч контекста. rt уже найден Canvas'ом и
    // даёт final-rect/rotation/pivot/scale в canvas-pixel space.
    virtual void Render(RectTransform& rt, GraphicContext& ctx) = 0;

protected:
    Graphic() = default;
};

} // namespace Fire2D
