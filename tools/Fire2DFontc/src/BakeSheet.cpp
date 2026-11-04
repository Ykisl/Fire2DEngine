// Шрифт из листа(ов) с нарисованными глифами (пиксель-арт, рукописные шрифты).
//
//   sheet "font.png" {
//       grid 6 8 [offset X Y] [spacing X Y]    // сетка; за ней chars - символы по
//       chars "ABC..."                        // клеткам слева направо, сверху вниз
//       grid 6 8 offset 40 0                  // ещё сетка того же листа (свои chars)
//       chars "XYZ"
//       baseline 7                            // строка базовой линии от верха клетки
//       glyph "W" rect 0 64 8 8               // глиф вне сетки / другого размера
//   }
//
// Пропорциональный режим (дефолт): ширина глифа - от первого до последнего
// непрозрачного столбца, advance = ширина + letter_spacing. Моноширинный
// (proportional false): глиф = клетка целиком, advance = клетка + spacing.
//
// Тот же разбор - у атласов спрайтов (atlas { }: картинка = текстура атласа,
// глифы - его спрайты или клетки) и отдельных картинок (glyph image) - см.
// BakeBitmap.cpp.

#include "FontBuild.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace fs = std::filesystem;

namespace Fire2D::Fontc {

namespace {

uint8_t AlphaAt(const SheetImage& im, int x, int y) { return im.rgba[(size_t(y) * im.w + x) * 4 + 3]; }

} // namespace

bool BakeSheetCells(const FontAsset& a, const Sheet& s, const SheetImage& im, const std::string& where,
                    int page, SheetMetrics& m, FontBuild& out, std::string& err) {
    std::unordered_map<uint32_t, size_t> index;   // codepoint -> out.glyphs
    for (size_t i = 0; i < out.glyphs.size(); ++i) index[out.glyphs[i].codepoint] = i;
    auto atLine = [](int line) { return line > 0 ? "line " + std::to_string(line) + ": " : std::string(); };

    // Сетки.
    std::vector<std::pair<int, int>> geo;          // cols, rows
    for (const GridSection& g : s.grids) {
        const std::string at = where + atLine(g.line) + "grid " + std::to_string(g.cellW) + " " +
                               std::to_string(g.cellH) + ": ";
        if (g.cellW <= 0 || g.cellH <= 0 || g.offsetX < 0 || g.offsetY < 0 || g.spacingX < 0 || g.spacingY < 0) {
            err = at + "cell must be > 0, offset/spacing >= 0"; return false;
        }
        const int aw = im.w - g.offsetX, ah = im.h - g.offsetY;
        const int cols = aw >= g.cellW ? (aw + g.spacingX) / (g.cellW + g.spacingX) : 0;
        const int rows = ah >= g.cellH ? (ah + g.spacingY) / (g.cellH + g.spacingY) : 0;
        if (cols * rows == 0) {
            err = at + "no cell fits the " + std::to_string(im.w) + "x" + std::to_string(im.h) + " image"; return false;
        }
        if (g.chars.empty()) { err = at + "no chars \"...\" after it"; return false; }
        if (int(g.chars.size()) > cols * rows) {
            err = at + "chars lists " + std::to_string(g.chars.size()) + " characters but the " +
                  std::to_string(cols) + "x" + std::to_string(rows) + " grid has only " +
                  std::to_string(cols * rows) + " cells";
            return false;
        }
        geo.push_back({ cols, rows });
    }

    // Базовая линия и метрики строки. Метрики задают сетки (у первого блока -
    // основа); блок без сеток (значки rect / sprite / image) - только если до
    // него метрик не было: значок крупнее букв не раздувает строку. TTF / BMFont
    // задают метрики сами (m.fixed).
    int refH = 0;
    for (const auto& g : s.grids) refH = std::max(refH, g.cellH);
    if (refH == 0) for (const auto& g : s.glyphs) if (g.hasRect) refH = std::max(refH, g.rh);
    if (refH == 0) { err = where + "no grid and no glyph rects"; return false; }
    const int baseline = s.baseline ? *s.baseline : a.baseline ? *a.baseline : refH;
    if (baseline < 0 || (!s.grids.empty() && baseline > refH)) {
        err = where + "baseline must be within 0.." + std::to_string(refH); return false;
    }
    if (!m.fixed && (!s.grids.empty() || !m.set)) {
        if (!m.set) {
            m.ascent = float(baseline); m.descent = -float(refH - baseline); m.baseSize = float(refH);
            m.set = true;
        } else {
            m.ascent  = std::max(m.ascent, float(baseline));
            m.descent = std::min(m.descent, -float(refH - baseline));
        }
    }
    if (m.defaultSpace == 0) {
        const int cellW = !s.grids.empty() ? s.grids[0].cellW : refH;
        m.defaultSpace = a.proportional ? std::max(1, (cellW + 1) / 2) : cellW;
    }
    const int spacing = a.letterSpacing ? *a.letterSpacing : (a.proportional ? 1 : 0);

    auto overrideFor = [&](uint32_t cp) -> const GlyphOverride* {
        for (const auto& g : s.glyphs) if (g.codepoint == cp) return &g;
        return nullptr;
    };

    auto bake = [&](uint32_t cp, int rx, int ry, int rw, int rh, bool inCell, const GlyphOverride* ov) -> bool {
        if (rx < 0 || ry < 0 || rw <= 0 || rh <= 0 || rx + rw > im.w || ry + rh > im.h) {
            err = where + CharName(cp) + " rect is outside the " + std::to_string(im.w) + "x" +
                  std::to_string(im.h) + " image"; return false;
        }
        if (index.count(cp)) { err = where + CharName(cp) + " is defined twice"; return false; }
        int l = 0, r = rw - 1;
        if (a.proportional) {
            l = rw; r = -1;
            for (int x = 0; x < rw; ++x)
                for (int y = 0; y < rh; ++y)
                    if (AlphaAt(im, rx + x, ry + y)) { l = std::min(l, x); r = std::max(r, x); break; }
        } else {
            bool any = false;
            for (int y = 0; y < rh && !any; ++y)
                for (int x = 0; x < rw && !any; ++x) any = AlphaAt(im, rx + x, ry + y) != 0;
            if (!any) { l = rw; r = -1; }
        }
        GlyphBitmap g;
        g.codepoint = cp;
        g.page      = page;
        const bool empty = r < l;
        if (!empty) {
            g.w = r - l + 1; g.h = rh;
            g.srcX = rx + l; g.srcY = ry;
            g.rgba.resize(size_t(g.w) * g.h * 4);
            for (int y = 0; y < g.h; ++y)
                std::copy_n(&im.rgba[(size_t(ry + y) * im.w + rx + l) * 4], size_t(g.w) * 4,
                            &g.rgba[size_t(y) * g.w * 4]);
            g.xoff = a.proportional ? 0.0f : float(l);
            g.yoff = -float(inCell ? baseline : std::min(baseline, rh));
            g.xadvance = float((a.proportional ? g.w : rw) + spacing);
        } else {
            g.xadvance = float(a.spaceWidth ? *a.spaceWidth : m.defaultSpace);
            if (cp != ' ' && cp != 0xA0)
                out.warnings.push_back(where + CharName(cp) + ": empty cell, drawn as a space");
        }
        if (ov) {
            g.xoff += float(ov->dx);
            g.yoff += float(ov->dy);
            if (ov->advance) g.xadvance = float(*ov->advance);
        }
        index[cp] = out.glyphs.size();
        out.glyphs.push_back(std::move(g));
        return true;
    };

    std::vector<uint32_t> inGrids;
    for (size_t gi = 0; gi < s.grids.size(); ++gi) {
        const GridSection& gr = s.grids[gi];
        const int cols = geo[gi].first;
        for (size_t i = 0; i < gr.chars.size(); ++i) {
            const uint32_t cp = gr.chars[i];
            inGrids.push_back(cp);
            const GlyphOverride* ov = overrideFor(cp);
            if (ov && ov->hasRect) {
                if (!bake(cp, ov->rx, ov->ry, ov->rw, ov->rh, false, ov)) return false;
                continue;
            }
            const int col = int(i) % cols, row = int(i) / cols;
            if (!bake(cp, gr.offsetX + col * (gr.cellW + gr.spacingX), gr.offsetY + row * (gr.cellH + gr.spacingY),
                      gr.cellW, gr.cellH, true, ov)) return false;
        }
    }
    // Глифы только из rect (не в chars).
    for (const auto& g : s.glyphs) {
        if (!g.hasRect || std::find(inGrids.begin(), inGrids.end(), g.codepoint) != inGrids.end()) continue;
        if (!bake(g.codepoint, g.rx, g.ry, g.rw, g.rh, false, &g)) return false;
    }
    // offset/advance для символов, которых нет - ошибка (опечатка).
    for (const auto& g : s.glyphs)
        if (!index.count(g.codepoint)) {
            err = where + atLine(g.line) + "glyph " + CharName(g.codepoint) + " is not in this block";
            return false;
        }
    return true;
}

} // namespace Fire2D::Fontc
