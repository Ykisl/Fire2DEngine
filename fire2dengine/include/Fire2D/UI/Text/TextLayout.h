#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/UI/Text/RichText.h"

#include <cstdint>
#include <vector>

namespace Fire2D::Graphics { class Font; }

namespace Fire2D::UI {

enum class TextAlign : uint8_t { Left,   Center, Right };
enum class VertAlign : uint8_t { Top,    Middle, Bottom };

} // namespace Fire2D::UI

namespace Fire2D::UI {

// Глиф, готовый к отрисовке: прямоугольник в пространстве вёрстки (Y вверх)
// + UV в текстуре его страницы (Font::PageTexture(page), top-down) + стиль.
struct GlyphQuad {
    Math::Rect rect;          // x, y = левый НИЖНИЙ угол
    Math::Rect uv;
    uint16_t   page   = 0;
    Color      color  = Color::White();
    bool       bold   = false;
    bool       italic = false;
};

struct TextLayoutSettings {
    float      fontSize = 32.0f;                    // единиц вёрстки на baseSize шрифта
    TextAlign  alignH   = TextAlign::Left;
    VertAlign  alignV   = VertAlign::Top;
    // Текст выравнивается внутри box (Y вверх). Нулевой размер - выравнивание
    // относительно точки (x, y): Center/Middle - центр текста в этой точке.
    Math::Rect box      = { 0.0f, 0.0f, 0.0f, 0.0f };
    // Пиксельная сетка вывода: сколько единиц вёрстки в одном пикселе экрана
    // и где пиксель с индексом 0. > 0 и шрифт IsPixel() - масштаб глифа
    // округляется до целого числа пикселей на texel, глифы встают на сетку
    // (чёткий пиксель-арт без "плывущих" букв). 0 - без привязки.
    float      unitsPerPixel = 0.0f;
    Math::Vec2 pixelOrigin   = { 0.0f, 0.0f };
    // If even three periods cannot fit, emit an empty line.
    bool       ellipsize     = false;
};

struct TextLayoutResult {
    Math::Rect bounds;        // рамка блока текста (строки целиком), Y вверх
    float      scale = 0.0f;  // единиц вёрстки на пиксель шрифта (с учётом привязки)
    bool       snapped = false;
};

// Раскладка строк (UI::ParseStyledText) в глифы: выравнивание, кернинг,
// межстрочный интервал, жирный для растровых шрифтов (повтор глифа со
// сдвигом на texel), привязка пиксельных шрифтов к сетке. Используют UI Text
// и мировой TextRenderer.
FIRE2D_EXPORT TextLayoutResult LayoutText(const Graphics::Font& font,
                                          const std::vector<StyledLine>& lines,
                                          const TextLayoutSettings& settings,
                                          std::vector<GlyphQuad>& out);

} // namespace Fire2D::UI
