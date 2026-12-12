#include "Fire2D/UI/Text.h"

#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/UI/RectTransform.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/UI/Text/RichText.h"
#include "Fire2D/UI/Text/TextLayout.h"

#include <algorithm>
#include <vector>

namespace Fire2D::UI {

void Text::Render(RectTransform& rt, GraphicContext& ctx) {
    if (!IsEnabled() || !font || text.empty()) return;
    if (font->BaseSize() <= 0.0f) return;

    const bool useSdf = font->Type() == Graphics::FontType::Sdf && ctx.HasText();
    if (!useSdf && !ctx.HasSprites()) return;

    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, color, fontSize, richText, lines);

    UI::TextLayoutSettings ls;
    ls.fontSize = fontSize;
    ls.alignH   = alignH;
    ls.alignV   = alignV;
    ls.box      = rt.GetRect();
    ls.ellipsize = ellipsize;
    if (pixelSnap && ctx.pixelsPerUnit > 0.0f) ls.unitsPerPixel = 1.0f / ctx.pixelsPerUnit;

    std::vector<UI::GlyphQuad> quads;
    UI::LayoutText(*font, lines, ls, quads);
    if (quads.empty()) return;

    // Батч берём один раз на весь текст: медиация сливает другой вид батча
    // (картинки, стоящие в дереве раньше, ложатся раньше текста).
    SDFTextBatch*          sdfBatch    = useSdf ? ctx.Text() : nullptr;
    Graphics::SpriteBatch* spriteBatch = useSdf ? nullptr : ctx.Sprites();

    for (const auto& g : quads) {
        const Math::Vec2 center = { g.rect.x + g.rect.width * 0.5f, g.rect.y + g.rect.height * 0.5f };
        if (useSdf) {
            SDFTextQuad q;
            q.texture  = font->PageTexture(g.page);
            q.position = center;
            q.size     = { g.rect.width, g.rect.height };
            q.origin   = { 0.5f, 0.5f };
            q.color    = g.color;
            q.uvRect   = g.uv;
            // Bold: per-vertex SDF-weight (TMP-style сдвиг порога).
            q.weight     = std::clamp(sdfWeight + (g.bold ? 0.10f : 0.0f), -0.45f, 0.45f);
            // Italic: shear top vertices на ~15° (tan ≈ 0.268).
            q.italicSkew = g.italic ? g.rect.height * 0.268f : 0.0f;
            sdfBatch->Draw(q);
        } else {
            Graphics::Sprite sp;
            sp.texture  = font->PageTexture(g.page);
            sp.position = { center.x, center.y, 0.0f };
            sp.size     = { g.rect.width, g.rect.height };
            sp.origin   = { 0.5f, 0.5f };
            sp.rotation = Math::Quat::Identity();
            sp.color    = g.color;
            sp.uvRect   = g.uv;
            spriteBatch->Draw(sp);
        }
    }
}

} // namespace Fire2D::UI
