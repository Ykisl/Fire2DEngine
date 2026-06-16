#include "Fire2D/UI/Text.h"

#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/UI/RectTransform.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/UI/Text/RichText.h"

#include <vector>

namespace Fire2D {

namespace {

// Считает ширину одной строки в pixel'ах для текущего baseSize.
float LineWidth(const Graphics::Font& font, const UI::StyledLine& line, float baseSize) {
    float w = 0.0f;
    for (const auto& sc : line.chars) {
        if (const auto* g = font.GetGlyph(sc.codepoint)) {
            w += g->xadvance * (sc.fontSize / baseSize);
        }
    }
    return w;
}

} // namespace

void Text::Render(RectTransform& rt, GraphicContext& ctx) {
    if (!IsEnabled() || !font || text.empty()) return;
    if (font->BaseSize() <= 0.0f) return;

    const bool useSdf = font->IsSdf() && ctx.sdfTextBatch;
    if (!useSdf && !ctx.spriteBatch) return;

    const float baseSize = font->BaseSize();
    const Math::Rect r   = rt.GetRect();

    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, color, fontSize, richText, lines);

    // line-height и baseline считаем по дефолтному fontSize (упрощение для
    // смешанных размеров: позицию строк определяет глобальный font size, а
    // отдельные глифы внутри могут быть крупнее/меньше).
    const float globalScale = fontSize / baseSize;
    const float globalLineH = font->LineHeight() * globalScale;
    const float globalAscent  = font->Ascent()  * globalScale;
    const float globalDescent = font->Descent() * globalScale;
    const float totalH        = globalLineH * (float)lines.size();

    float firstBaselineY;
    switch (alignV) {
        case VertAlign::Top:
            firstBaselineY = r.y + r.height - globalAscent;
            break;
        case VertAlign::Bottom:
            firstBaselineY = r.y - globalDescent
                           + globalLineH * ((float)lines.size() - 1.0f);
            break;
        case VertAlign::Middle:
        default:
            firstBaselineY = r.y + (r.height + totalH) * 0.5f - globalAscent;
            break;
    }

    for (size_t li = 0; li < lines.size(); ++li) {
        const auto& line = lines[li];
        const float baselineY = firstBaselineY - globalLineH * (float)li;

        const float textWidth = LineWidth(*font, line, baseSize);
        float cursorX;
        switch (alignH) {
            case TextAlign::Center: cursorX = r.x + (r.width - textWidth) * 0.5f; break;
            case TextAlign::Right:  cursorX = r.x + r.width - textWidth;          break;
            case TextAlign::Left:
            default:                cursorX = r.x;                                break;
        }

        for (const auto& sc : line.chars) {
            const auto* g = font->GetGlyph(sc.codepoint);
            if (!g) continue;

            const float scale = sc.fontSize / baseSize;

            if (g->w > 0.0f && g->h > 0.0f) {
                const float left  = cursorX + g->xoff * scale;
                const float right = left + g->w * scale;
                const float top   = baselineY - g->yoff * scale;
                const float bot   = top - g->h * scale;

                if (useSdf) {
                    SDFTextQuad q;
                    q.texture  = font->Atlas();
                    q.position = { (left + right) * 0.5f, (bot + top) * 0.5f };
                    q.size     = { right - left, top - bot };
                    q.origin   = { 0.5f, 0.5f };
                    q.color    = sc.color;
                    q.uvRect   = { g->u0, g->v0, g->u1 - g->u0, g->v1 - g->v0 };
                    // Bold: per-vertex SDF-weight (TMP-style сдвиг порога).
                    q.weight     = sc.bold   ? 0.10f : 0.0f;
                    // Italic: shear top vertices на ~15° (tan ≈ 0.268).
                    q.italicSkew = sc.italic ? (top - bot) * 0.268f : 0.0f;
                    ctx.sdfTextBatch->Draw(q);
                } else {
                    Graphics::Sprite s;
                    s.texture  = font->Atlas();
                    s.position = { (left + right) * 0.5f, (bot + top) * 0.5f, 0.0f };
                    s.size     = { right - left, top - bot };
                    s.origin   = { 0.5f, 0.5f };
                    s.rotation = Math::Quat::Identity();
                    s.color    = sc.color;
                    s.uvRect   = { g->u0, g->v0, g->u1 - g->u0, g->v1 - g->v0 };
                    ctx.spriteBatch->Draw(s);
                }
            }

            cursorX += g->xadvance * scale;
        }
    }
}

} // namespace Fire2D
