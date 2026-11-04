// Bitmap-шрифт: источники глифов в любом сочетании.
//
//   font "Hud" {
//       type bitmap
//       source "m5x7.ttf"  pixel_size 16  glyphs { range 32 126 }   // или bmfont "x.fnt"
//       sheet "extra.png" { grid 6 8  chars "+-:" }                 // лист -> свой атлас
//       glyph "★" image "star.png"                                  // картинка -> свой атлас
//       atlas "HudSprites.spriteatlas" {                            // атлас спрайтов:
//           grid 6 8  chars "0123456789"                            //   клетки его картинки
//           glyph "●" sprite "coin"                                 //   спрайт по имени
//       }
//   }
//
// Свои пиксели (TTF, BMFont, листы, картинки) пакуются в атлас шрифта -
// страница 0. Каждый атлас спрайтов - отдельная страница 1..N: пиксели не
// копируются, глифы рисуются его текстурой (в .fnt - путь к атласу). Атлас
// собирается здесь же той же функцией, что и Fire2DAtlasc (Fire2DAtlasBuild),
// поэтому прямоугольники и размер текстуры совпадают с настоящим атласом.
//
// Метрики строки: TTF / BMFont, иначе сетки листов и атласов (затем значки -
// только если сеток нет).

#include "FontBuild.h"

#include "AtlasBuild.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace fs = std::filesystem;

namespace Fire2D::Fontc {

namespace {

bool HasPictureGlyph(const Sheet& s) {
    return std::any_of(s.glyphs.begin(), s.glyphs.end(),
                       [](const GlyphOverride& g) { return g.hasRect || !g.sprite.empty(); });
}

std::string LineOf(int line) { return line > 0 ? "line " + std::to_string(line) + ": " : std::string(); }

} // namespace

bool BakeBitmap(const FontAsset& a, const fs::path& assetDir, FontBuild& out, std::string& err) {
    if (!a.ttfPath.empty())    { if (!BakeTtf   (a, assetDir, out, err)) return false; out.metricsFixed = true; }
    if (!a.bmfontPath.empty()) { if (!BakeBmfont(a, assetDir, out, err)) return false; out.metricsFixed = true; }
    bool ownPixels = out.metricsFixed;

    SheetMetrics m;
    m.fixed = out.metricsFixed;

    // Блоки: сначала с сетками (задают метрики строки), затем значки.
    struct Item { const Sheet* s; bool atlas; };
    std::vector<Item> order;
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& s : a.sheets)  if (s.grids.empty() == (pass == 1)) order.push_back({ &s, false });
        for (const auto& s : a.atlases) if (s.grids.empty() == (pass == 1)) order.push_back({ &s, true });
    }

    std::map<std::string, std::pair<int, Atlasc::AtlasResult>> built;   // .spriteatlas -> (страница, атлас)
    std::error_code ec;
    const fs::path fontDir = fs::absolute(assetDir.empty() ? fs::path(".") : assetDir, ec).lexically_normal();

    for (const Item& it : order) {
        const Sheet& s = *it.s;
        const std::string kind = it.atlas ? "atlas" : "sheet";
        if (s.grids.empty() && !HasPictureGlyph(s)) {
            err = LineOf(s.line) + kind + " \"" + s.path + "\": no glyphs - add grid W H + chars \"...\" or glyph \"c\" " +
                  (it.atlas ? "sprite \"name\"" : "rect X Y W H");
            return false;
        }
        fs::path path(s.path);
        if (path.is_relative()) path = assetDir / path;
        const std::string where = LineOf(s.line) + kind + " \"" + s.path + "\": ";

        if (!it.atlas) {
            SheetImage im;
            if (!LoadImageRgba(path, im.w, im.h, im.rgba, err)) return false;
            out.deps.push_back(path);
            out.colorSource = ownPixels = true;
            if (!BakeSheetCells(a, s, im, where, 0, m, out, err)) return false;
            continue;
        }

        // --- Атлас спрайтов: заимствованная страница ---
        const std::string key = fs::absolute(path, ec).lexically_normal().generic_string();
        auto found = built.find(key);
        if (found == built.end()) {
            Atlasc::AtlasResult r;
            std::string why;
            if (!Atlasc::BuildAtlas(path, r, why)) { err = where + why; return false; }
            out.deps.push_back(path);
            out.deps.insert(out.deps.end(), r.deps.begin(), r.deps.end());

            // Путь атласа от папки шрифта, без расширения - так же лежат ключи в
            // .fres (папки assets/ повторяются в паке).
            const fs::path rel = fs::path(key).parent_path().lexically_relative(fontDir);
            if (rel.empty()) { err = where + "cannot reach the atlas by a relative path from the font"; return false; }
            BorrowedAtlas b;
            b.declPath  = key;
            b.ref       = (rel == "." ? path.stem() : rel / path.stem()).generic_string();
            b.w         = r.width;
            b.h         = r.height;
            b.nearest   = r.filter == Atlasc::AtlasFilter::Nearest;
            b.filterSet = r.filter != Atlasc::AtlasFilter::Default;
            out.atlases.push_back(b);
            found = built.emplace(key, std::make_pair(int(out.atlases.size()), std::move(r))).first;
        }
        const int                  page  = found->second.first;
        const Atlasc::AtlasResult& atlas = found->second.second;

        // Клетки и rect - пиксели картинки атласа: только у атласа "как есть".
        Sheet cells = s;
        const bool coords = !cells.grids.empty() ||
            std::any_of(cells.glyphs.begin(), cells.glyphs.end(), [](const GlyphOverride& g) { return g.hasRect; });
        if (coords && !atlas.asIs) {
            err = where + "grid / glyph rect use pixels of the atlas image, but this atlas repacks its sprites "
                  "(repack true / sprite files / source): take glyphs by name - glyph \"c\" sprite \"name\"";
            return false;
        }
        for (auto& g : cells.glyphs) {
            if (g.sprite.empty()) continue;
            const Atlasc::AtlasPlacement* p = atlas.Find(g.sprite);
            if (!p) {
                std::string names;
                for (const auto& q : atlas.placements) {
                    if (names.size() > 80) { names += ", ..."; break; }
                    names += (names.empty() ? "" : ", ") + q.name;
                }
                err = LineOf(g.line) + "glyph " + CharName(g.codepoint) + ": atlas \"" + s.path +
                      "\" has no sprite \"" + g.sprite + "\" (it has: " + names + ")";
                return false;
            }
            g.hasRect = true;
            g.rx = p->x; g.ry = p->y; g.rw = p->w; g.rh = p->h;
        }
        SheetImage im;
        im.w = atlas.width; im.h = atlas.height;
        im.rgba = atlas.pixels;
        if (!BakeSheetCells(a, cells, im, where, page, m, out, err)) return false;
    }

    // --- Отдельные картинки: каждая - глиф целиком (низ на базовой линии) ---
    for (const GlyphOverride& g : a.images) {
        fs::path path(g.image);
        if (path.is_relative()) path = assetDir / path;
        SheetImage im;
        if (!LoadImageRgba(path, im.w, im.h, im.rgba, err)) return false;
        out.deps.push_back(path);
        out.colorSource = ownPixels = true;
        Sheet one;
        one.path = g.image;
        GlyphOverride r = g;
        r.hasRect = true; r.rx = 0; r.ry = 0; r.rw = im.w; r.rh = im.h;
        r.image.clear();
        one.glyphs.push_back(r);
        const std::string where = LineOf(g.line) + "glyph " + CharName(g.codepoint) + " image \"" + g.image + "\": ";
        if (!BakeSheetCells(a, one, im, where, 0, m, out, err)) return false;
    }

    // --- Метрики строки и пробел ---
    if (!out.metricsFixed) {
        out.ascent   = m.ascent;
        out.descent  = m.descent;
        out.baseSize = m.baseSize;
        out.lineGap  = 1.0f;   // строка = высота клетки + 1 px (line_height перекрывает)
    }
    if (std::none_of(out.glyphs.begin(), out.glyphs.end(), [](const GlyphBitmap& g) { return g.codepoint == ' '; })) {
        GlyphBitmap sp;
        sp.codepoint = ' ';
        sp.xadvance  = float(a.spaceWidth ? *a.spaceWidth
                           : m.defaultSpace > 0 ? m.defaultSpace
                           : std::max(1, int(std::lround(out.baseSize / 3.0f))));
        out.glyphs.push_back(sp);
    }

    // --- Пиксельный ли шрифт ---
    // Свои пиксели решают filter шрифта (TTF / BMFont - сами); без них - атласы.
    if (!out.metricsFixed && ownPixels) out.pixel = a.filter != Filter::Linear;
    if (!ownPixels)
        out.pixel = std::all_of(out.atlases.begin(), out.atlases.end(), [](const BorrowedAtlas& b) { return b.nearest; });
    for (const auto& b : out.atlases) {
        if (out.pixel && !b.nearest)
            out.warnings.push_back("atlas " + b.ref + " has no 'filter nearest': its glyphs will not be pixel-crisp "
                                   "next to the rest - add filter nearest to the .spriteatlas");
        else if (!out.pixel && !b.filterSet)
            out.warnings.push_back("atlas " + b.ref + " sets no filter: the font will not snap to pixels "
                                   "(pixel art: add 'filter nearest' to the .spriteatlas; smooth: 'filter linear')");
    }
    return true;
}

} // namespace Fire2D::Fontc
