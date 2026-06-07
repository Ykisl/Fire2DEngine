#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/Scene/Component.h"

#include <memory>

namespace Fire2D {

// UI-картинка. Рендерится Canvas'ом, используя RectTransform для размера и
// позиции. Без texture — заполняется одним цветом (как Unity Image без sprite).
class FIRE2D_EXPORT Image : public Component {
public:
    std::shared_ptr<Graphics::Texture> texture;
    Math::Vec4 color  = { 1.0f, 1.0f, 1.0f, 1.0f };
    // Подобласть текстуры (UV в нормализованных координатах). По умолчанию —
    // вся текстура. Y-вверх.
    Math::Rect uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
    bool       enabled = true;
};

} // namespace Fire2D
