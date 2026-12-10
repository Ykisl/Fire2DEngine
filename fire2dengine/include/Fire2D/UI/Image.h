#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AtlasSprite.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/UI/Graphic.h"

#include <memory>

namespace Fire2D::UI {

// UI-картинка. Текстура + цвет + uv-rect. Без texture рисует залитый rect
// (через Texture::White() как fallback). Конкретный Graphic, кладёт quad
// в spriteBatch контекста.
class FIRE2D_EXPORT Image : public Graphic {
public:
    std::shared_ptr<Graphics::Texture> texture;
    Color      color  = Color::White();
    // Подобласть текстуры (UV в нормализованных координатах). По умолчанию -
    // вся текстура. Отсчёт top-down, как в PNG: x,y - левый ВЕРХНИЙ угол
    // подобласти (y = 0 - верх картинки), h - вниз. Переворот под бэкенд
    // (GL) делает батч - см. CLAUDE.md "UV convention".
    Math::Rect uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };

    enum class Type { Simple, Sliced };
    Type type = Type::Simple;
    // Unity Sprite.border: left, bottom, right, top в пикселях исходного sprite.
    Math::Vec4 border = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool fillCenter = true;
    float pixelsPerUnitMultiplier = 1.0f;

    // Runtime mirror (Unity-style). Свапает UV при отрисовке.
    bool       flipX  = false;
    bool       flipY  = false;

    // Full 3D rotation берётся из rt.rotation() (RectTransform Quat) - см.
    // Graphics::Sprite. Идиомы для card-flip / achievement-popup / tab-rotate
    // UI-эффектов:
    //   rt->SetRotation(Quat::Euler(0, 90, 0))   // card flip Y
    //   rt->SetRotation2D(angleRad)              // 2D logo spin
    // perspectiveStrength - UI рисуется под ORTHO-камерой в screen-pixel space.
    // Дефолт 1.0 = screen-space pseudo-perspective card-flip (работает из коробки:
    // rt->SetRotation(Quat::Euler(0,90,0)) и т.п.). Настоящая 3D-геометрия (ps=0)
    // под ortho клипалась бы по depth (corner.z в пикселях >> ortho range), поэтому
    // для UI дефолт - legacy fake-divide. 0 = real geometry (нужна перспективная
    // камера). См. SpriteRenderer.
    float      perspectiveStrength = 1.0f;

    // Удобный shortcut для sprite из atlas'а - копирует texture + uvRect
    // одним вызовом. Чаще всего пара с Assets::GetSprite("name").
    void SetSprite(const Graphics::AtlasSprite& s) {
        texture = s.texture;
        uvRect  = s.uvRect;
    }

    void Render(RectTransform& rt, GraphicContext& ctx) override;
};

} // namespace Fire2D::UI
