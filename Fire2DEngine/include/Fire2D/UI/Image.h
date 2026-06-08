#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AtlasSprite.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/UI/Graphic.h"

#include <memory>

namespace Fire2D {

// UI-картинка. Текстура + цвет + uv-rect. Без texture рисует залитый rect
// (через Texture::White() как fallback). Конкретный Graphic, кладёт quad
// в spriteBatch контекста.
class FIRE2D_EXPORT Image : public Graphic {
public:
    std::shared_ptr<Graphics::Texture> texture;
    Color      color  = Color::White();
    // Подобласть текстуры (UV в нормализованных координатах). По умолчанию —
    // вся текстура. Y-вверх.
    Math::Rect uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
    // Runtime mirror (Unity-style). Свапает UV при отрисовке.
    bool       flipX  = false;
    bool       flipY  = false;

    // Pseudo-3D rotation (см. Graphics::Sprite). Удобно для card-flip /
    // achievement-popup / settings-tab-rotate UI-эффектов.
    float      pitch  = 0.0f;
    float      yaw    = 0.0f;
    float      perspectiveStrength = 1.0f;

    // Удобный shortcut для sprite из atlas'а — копирует texture + uvRect
    // одним вызовом. Чаще всего пара с Assets::GetSprite("name").
    void SetSprite(const Graphics::AtlasSprite& s) {
        texture = s.texture;
        uvRect  = s.uvRect;
    }

    void Render(RectTransform& rt, GraphicContext& ctx) override;
};

} // namespace Fire2D
