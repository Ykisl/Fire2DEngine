#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/UI/Text/TextLayout.h"

#include <memory>
#include <string>
#include <vector>

namespace Fire2D::Graphics { class Font; }

namespace Fire2D {

// Текст в игровом мире (Unity TextMeshPro / TextMesh): цифры урона, имена над
// персонажами, таблички. Рисуется в общем отсортированном проходе как спрайт
// (sortingLayer/sortingOrder/renderLayer - как у любого Renderer'а), ходит
// за своим GameObject'ом (позиция, поворот, масштаб).
//
//   auto* t = Instantiate<GameObject>()->AddComponent<TextRenderer>();
//   t->font     = Assets::LoadFont("fres://Pixel");
//   t->text     = "-12";
//   t->fontSize = 0.5f;                 // высота строки шрифта, мировые единицы
//   t->color    = Color::Red();
//
// Выравнивание - относительно позиции объекта (Center/Middle - центр текста в
// ней). Rich-text теги - как у UI Text (richText = true).
//
// Пиксельный шрифт под ортокамерой (pixelSnap): масштаб - целое число пикселей
// экрана на пиксель шрифта, глифы на пиксельной сетке камеры - не "плывут" при
// движении; fontSize округляется до ближайшего такого размера.
// SDF-шрифт масштабируется свободно; v1: SDF-текст лежит в плоскости z = 0 и
// поворачивается только вокруг Z (растровый - полный поворот объекта).
class FIRE2D_EXPORT TextRenderer : public Renderer {
public:
    std::shared_ptr<Graphics::Font> font;
    std::string text;                        // UTF-8, '\n' - новая строка
    Color       color     = Color::White();
    float       fontSize  = 1.0f;            // мировые единицы на baseSize шрифта
    UI::TextAlign alignH  = UI::TextAlign::Center;
    UI::VertAlign alignV  = UI::VertAlign::Middle;
    bool        richText  = false;
    bool        pixelSnap = true;

    // Мировой AABB глифов в позе отрисовки (поворот, масштаб, курсив). Пиксельный
    // шрифт с pixelSnap - nullopt: его масштаб и сдвиг выбирает камера.
    std::optional<Math::Bounds> WorldBounds() const override;
    void Render(Graphics::RenderContext& ctx) override;

private:
    // Разбор rich-text + вёрстка с полями рендерера поверх settings (привязка).
    void Layout(const UI::TextLayoutSettings& settings, std::vector<UI::GlyphQuad>& quads) const;
};

} // namespace Fire2D
