#include "Fire2D/UI/Text/TextLayout.h"

#include "Fire2D/Graphics/Text/Font.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Fire2D::UI {

TextLayoutResult LayoutText(const Graphics::Font& font, const std::vector<StyledLine>& lines,
                            const TextLayoutSettings& s, std::vector<GlyphQuad>& out) {
    TextLayoutResult res;
    const float baseSize = font.BaseSize();
    if (baseSize <= 0.0f || lines.empty()) return res;

    // Пиксельный шрифт на известной пиксельной сетке: texel глифа = целое
    // число пикселей экрана, глифы - на границах пикселей.
    const bool  snap   = font.IsPixel() && s.unitsPerPixel > 0.0f;
    const float u      = s.unitsPerPixel;
    const bool  raster = font.Type() != Graphics::FontType::Sdf;
    auto scaleFor = [&](float size) {
        float k = size / baseSize;
        if (snap) k = std::max(1.0f, std::round(k / u)) * u;
        return k;
    };
    auto snapX = [&](float v) { return snap ? s.pixelOrigin.x + std::round((v - s.pixelOrigin.x) / u) * u : v; };
    auto snapY = [&](float v) { return snap ? s.pixelOrigin.y + std::round((v - s.pixelOrigin.y) / u) * u : v; };

    // Растровый "жирный": глиф повторяется со сдвигом на texel, advance +1 texel.
    auto boldExtra = [&](const StyledChar& sc, float k) { return (sc.bold && raster) ? k : 0.0f; };

    auto advance = [&](float& width, uint32_t& prev, const StyledChar& sc) {
        const auto* g = font.GetGlyph(sc.codepoint);
        if (!g) { prev = 0; return; }
        const float k = scaleFor(sc.fontSize);
        if (prev) width += font.Kerning(prev, sc.codepoint) * k;
        width += g->xadvance * k + boldExtra(sc, k);
        prev = sc.codepoint;
    };
    auto lineWidth = [&](const StyledLine& line) {
        float w = 0.0f;
        uint32_t prev = 0;
        for (const auto& sc : line.chars) advance(w, prev, sc);
        return w;
    };

    // Only overflowed lines allocate a temporary run. Keep rich text styles,
    // kerning and bitmap font snapping consistent with the final layout.
    auto fit = [&](const StyledLine& line, StyledLine& result) {
        if (line.chars.empty() || !font.GetGlyph('.')) return;
        float width = 0;
        uint32_t prev = 0;
        size_t keep = 0;
        StyledChar suffix{};
        for (size_t i = 0; i < line.chars.size(); ++i) {
            const auto& sc = line.chars[i];
            StyledChar dot = sc;
            dot.codepoint = '.';
            float total = width;
            uint32_t last = prev;
            for (int j = 0; j < 3; ++j) advance(total, last, dot);
            if (total <= s.box.width) {
                keep = i;
                suffix = dot;
            }
            advance(width, prev, sc);
            if (width > s.box.width) break;
        }
        if (!suffix.codepoint) return;
        result.chars.assign(line.chars.begin(), line.chars.begin() + keep);
        result.chars.insert(result.chars.end(), 3, suffix);
    };

    // Строки и базовая линия - по общему fontSize (смешанные размеры внутри
    // строки не раздвигают её - как раньше в Text).
    const float K       = scaleFor(s.fontSize);
    const float lineH   = font.LineHeight() * K;
    const float ascent  = font.Ascent()  * K;
    const float descent = font.Descent() * K;
    // Видимый блок: строки без межстрочного интервала после последней.
    const float blockH  = lineH * float(lines.size() - 1) + ascent - descent;
    const Math::Rect& r = s.box;

    float firstBaseline;
    switch (s.alignV) {
        case VertAlign::Top:    firstBaseline = r.y + r.height - ascent; break;
        case VertAlign::Bottom: firstBaseline = r.y - descent + lineH * float(lines.size() - 1); break;
        case VertAlign::Middle:
        default:                firstBaseline = r.y + (r.height + blockH) * 0.5f - ascent; break;
    }
    firstBaseline = snapY(firstBaseline);

    float minX = std::numeric_limits<float>::max(), maxX = -minX;
    for (size_t li = 0; li < lines.size(); ++li) {
        const float baseline = firstBaseline - lineH * float(li);
        float width = lineWidth(lines[li]);
        const bool truncate = s.ellipsize && width > r.width;
        StyledLine shortened;
        if (truncate) {
            fit(lines[li], shortened);
            width = lineWidth(shortened);
        }
        const StyledLine& line = truncate ? shortened : lines[li];
        float cursor;
        switch (s.alignH) {
            case TextAlign::Center: cursor = r.x + (r.width - width) * 0.5f; break;
            case TextAlign::Right:  cursor = r.x + r.width - width;          break;
            case TextAlign::Left:
            default:                cursor = r.x;                            break;
        }
        cursor = snapX(cursor);
        minX = std::min(minX, cursor);
        maxX = std::max(maxX, cursor + width);

        uint32_t prev = 0;
        for (const auto& sc : line.chars) {
            const auto* g = font.GetGlyph(sc.codepoint);
            if (!g) { prev = 0; continue; }
            const float k = scaleFor(sc.fontSize);
            if (prev) cursor += font.Kerning(prev, sc.codepoint) * k;
            if (g->w > 0.0f && g->h > 0.0f) {
                float left = cursor + g->xoff * k;
                float top  = baseline - g->yoff * k;
                if (snap) { left = snapX(left); top = snapY(top); }
                const float w = g->w * k, h = g->h * k;
                GlyphQuad q;
                q.rect   = { left, top - h, w, h };
                q.uv     = { g->u0, g->v0, g->u1 - g->u0, g->v1 - g->v0 };
                q.page   = g->page;
                q.color  = sc.color;
                q.bold   = sc.bold;
                q.italic = sc.italic;
                out.push_back(q);
                if (sc.bold && raster) { q.rect.x += k; out.push_back(q); }
            }
            cursor += g->xadvance * k + boldExtra(sc, k);
            prev = sc.codepoint;
        }
    }

    const float top    = firstBaseline + ascent;
    const float bottom = firstBaseline - lineH * float(lines.size() - 1) + descent;
    res.bounds  = { minX, bottom, std::max(0.0f, maxX - minX), top - bottom };
    res.scale   = K;
    res.snapped = snap;
    return res;
}

} // namespace Fire2D::UI
