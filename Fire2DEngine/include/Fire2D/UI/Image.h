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
    // Подобласть текстуры (UV в нормализованных координатах). По умолчанию -
    // вся текстура. Y-вверх.
    Math::Rect uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
    // Runtime mirror (Unity-style). Свапает UV при отрисовке.
    bool       flipX  = false;
    bool       flipY  = false;

    // Full 3D rotation берётся из rt.rotation() (RectTransform Quat) - см.
    // Graphics::Sprite. Идиомы для card-flip / achievement-popup / tab-rotate
    // UI-эффектов:
    //   rt->SetRotation(Quat::Euler(0, 90, 0))   // card flip Y
    //   rt->SetRotation2D(angleRad)              // 2D logo spin
    // perspectiveStrength - см. SpriteRenderer. 0 (дефолт) = настоящая 3D-
    // геометрия; >0 = legacy ortho fake-divide.
    float      perspectiveStrength = 0.0f;

    // Удобный shortcut для sprite из atlas'а - копирует texture + uvRect
    // одним вызовом. Чаще всего пара с Assets::GetSprite("name").
    void SetSprite(const Graphics::AtlasSprite& s) {
        texture = s.texture;
        uvRect  = s.uvRect;
    }

    void Render(RectTransform& rt, GraphicContext& ctx) override;
};

} // namespace Fire2D
