// Общий хвост Fire2DFontc: поправки из .font, упаковка своего атласа, данные
// шрифта (IO::FontData) и их запись в .fnt (IO::WriteFontData). Глифы из атласов
// спрайтов в свой атлас не попадают: их UV - прямоугольники в текстуре атласа, в
// данных - путь к атласу (заимствованная страница).

#include "FontBuild.h"

#include "Fire2D/IO/Font/FontSerialization.h"
#include "Fire2D/IO/Image/PngDecode.h"

#include "stb_rect_pack.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <unordered_map>

namespace fs = std::filesystem;

namespace Fire2D::Fontc {

bool LoadImageRgba(const fs::path& p, int& w, int& h, std::vector<uint8_t>& rgba, std::string& err) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) { err = "cannot read image '" + p.string() + "'"; return false; }
    const std::streamoff size = f.tellg();
    std::vector<uint8_t> bytes(static_cast<size_t>(size > 0 ? size : 0));
    f.seekg(0);
    if (!bytes.empty()) f.read(reinterpret_cast<char*>(bytes.data()), size);
    auto img = IO::DecodePng(bytes.data(), bytes.size());
    if (!img.ok()) { err = "cannot decode '" + p.string() + "': " + (img.error ? img.error : "?"); return false; }
    w = int(img.width); h = int(img.height);
    rgba = std::move(img.rgba);
    return true;
}

namespace {

// Пары регистров для case_fallback: латиница, кириллица, Ё.
uint32_t OtherCase(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0x430 && cp <= 0x44F) return cp - 0x20;
    if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;
    if (cp == 0x451) return 0x401;
    if (cp == 0x401) return 0x451;
    return 0;
}

} // namespace

bool BuildFnt(const FontAsset& a, FontBuild& b, WriteResult& out, std::string& err) {
    std::unordered_map<uint32_t, size_t> index;
    for (size_t i = 0; i < b.glyphs.size(); ++i) index[b.glyphs[i].codepoint] = i;

    // --- Поправки glyph "c" offset/advance (уровень шрифта) -------------------
    for (const auto& ov : a.glyphs) {
        auto it = index.find(ov.codepoint);
        if (it == index.end()) { err = "glyph " + CharName(ov.codepoint) + " is not in the font"; return false; }
        GlyphBitmap& g = b.glyphs[it->second];
        g.xoff += float(ov.dx);
        g.yoff += float(ov.dy);
        if (ov.advance) g.xadvance = float(*ov.advance);
    }

    // --- case_fallback: нет строчных - берём прописные (и наоборот) ----------
    std::map<uint32_t, uint32_t> caseAlias;   // codepoint глифа -> его алиас другого регистра
    if (a.caseFallback) {
        const size_t n = b.glyphs.size();
        std::vector<GlyphBitmap> aliases;
        for (size_t i = 0; i < n; ++i) {
            const uint32_t other = OtherCase(b.glyphs[i].codepoint);
            if (!other || index.count(other)) continue;
            GlyphBitmap al;
            al.codepoint = other;
            al.xoff = b.glyphs[i].xoff; al.yoff = b.glyphs[i].yoff;
            al.xadvance = b.glyphs[i].xadvance;
            al.aliasOf = int(i);
            caseAlias[b.glyphs[i].codepoint] = other;
            aliases.push_back(std::move(al));
        }
        for (auto& al : aliases) { index[al.codepoint] = b.glyphs.size(); b.glyphs.push_back(std::move(al)); }
    }

    // --- Кернинг: ручные пары перекрывают источник ----------------------------
    std::map<std::pair<uint32_t, uint32_t>, float> kern;
    for (const auto& k : b.kerning) kern[{ k.first, k.second }] = k.amount;
    for (const auto& k : a.kerns) {
        if (!index.count(k.first) || !index.count(k.second)) {
            err = "kern " + CharName(k.first) + CharName(k.second) + ": character is not in the font"; return false;
        }
        kern[{ k.first, k.second }] = float(k.amount);
    }
    // Алиасы case_fallback выглядят как оригинал - и кернятся так же:
    // kern "TA" действует на "Ta", "tA", "ta" (явная пара алиаса главнее).
    if (!caseAlias.empty()) {
        auto variants = [&](uint32_t cp) {
            std::vector<uint32_t> v{ cp };
            if (auto it = caseAlias.find(cp); it != caseAlias.end()) v.push_back(it->second);
            return v;
        };
        const auto base = kern;
        for (const auto& [pair, amount] : base)
            for (uint32_t f : variants(pair.first))
                for (uint32_t s : variants(pair.second))
                    kern.emplace(std::make_pair(f, s), amount);   // emplace: не перетирает явные
    }

    // --- Метрики строки -------------------------------------------------------
    if (a.lineHeight) {
        if (*a.lineHeight <= 0) { err = "line_height must be > 0"; return false; }
        b.lineGap = float(*a.lineHeight) - (b.ascent - b.descent);
    }

    // --- R8 (тонируемый) или RGBA (свои цвета) - для своего атласа -----------
    auto own = [&](const GlyphBitmap& g) { return g.page == 0 && g.aliasOf < 0 && g.w > 0 && g.h > 0; };
    bool rgba = false;
    if (b.colorSource && !b.sdf) {
        if (a.color == ColorMode::Keep) {
            rgba = true;
        } else if (a.color == ColorMode::Auto) {
            // Тонируемый (R8) - только одноцветный СЕРЫЙ рисунок (белый / чёрный /
            // серый шрифт: цвет задаёт текст). Цветная картинка - даже одного
            // цвета (золотая звезда) - сохраняет свои цвета.
            bool first = true; uint8_t c0[3] = {};
            for (const auto& g : b.glyphs) {
                if (!own(g)) continue;
                for (size_t i = 0; i + 3 < g.rgba.size() && !rgba; i += 4) {
                    if (g.rgba[i + 3] == 0) continue;
                    if (first) {
                        std::memcpy(c0, &g.rgba[i], 3); first = false;
                        rgba = c0[0] != c0[1] || c0[1] != c0[2];
                    } else if (std::memcmp(c0, &g.rgba[i], 3) != 0) {
                        rgba = true;
                    }
                }
                if (rgba) break;
            }
            b.notes.push_back(rgba ? "colored glyphs: own atlas RGBA, text color multiplies them (color keep)"
                                   : "single gray-tone glyphs: tinted by the text color (color mono)");
        }
    }

    // --- Свой атлас (POT-квадрат, 1 px зазор): глифы страницы 0 --------------
    // place: индекс глифа-владельца пикселей -> (x, y) в текстуре его страницы.
    std::unordered_map<int, std::pair<int, int>> place;
    std::vector<stbrp_rect> rects;
    for (size_t i = 0; i < b.glyphs.size(); ++i) {
        const auto& g = b.glyphs[i];
        if (own(g)) {
            stbrp_rect r{}; r.id = int(i); r.w = g.w + 1; r.h = g.h + 1;
            rects.push_back(r);
        } else if (g.page > 0 && g.aliasOf < 0 && g.w > 0 && g.h > 0) {
            place[int(i)] = { g.srcX, g.srcY };            // атлас спрайтов: где глиф лежит в нём
        }
    }
    std::vector<uint8_t> atlas;
    int side = 0;
    if (!rects.empty()) {
        for (side = 64;; side *= 2) {
            if (side > a.maxSize) {
                err = "glyphs do not fit into a " + std::to_string(a.maxSize) + "x" +
                      std::to_string(a.maxSize) + " atlas (raise max_size, lower pixel_size or the glyph set)";
                return false;
            }
            std::vector<stbrp_node> nodes(static_cast<size_t>(side));
            stbrp_context ctx;
            stbrp_init_target(&ctx, side, side, nodes.data(), side);
            for (auto& r : rects) r.was_packed = 0;
            if (stbrp_pack_rects(&ctx, rects.data(), int(rects.size()))) break;
        }
        const int bpp = rgba ? 4 : 1;
        atlas.assign(size_t(side) * side * bpp, 0);
        for (const auto& r : rects) {
            const GlyphBitmap& g = b.glyphs[size_t(r.id)];
            place[r.id] = { r.x, r.y };
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x) {
                    const uint8_t* src = &g.rgba[(size_t(y) * g.w + x) * 4];
                    uint8_t* dst = &atlas[((size_t(r.y + y) * side) + r.x + x) * bpp];
                    if (rgba) std::memcpy(dst, src, 4);
                    else      dst[0] = src[3];
                }
        }
    }
    if (b.sdf && side == 0) { err = "no glyph pixels"; return false; }

    // --- Данные шрифта ----------------------------------------------------------
    IO::FontData font;
    font.type       = b.sdf ? Graphics::FontType::Sdf : Graphics::FontType::Bitmap;
    font.baseSize   = b.baseSize;
    font.ascent     = b.ascent;
    font.descent    = b.descent;
    font.lineGap    = b.lineGap;
    font.pixel      = b.pixel;
    font.sdfPadding = b.sdfPadding;

    // Символы - по кодовой точке (детерминированно).
    for (const auto& g : b.glyphs) {
        IO::FontCharacter c;
        c.codepoint      = g.codepoint;
        c.glyph.xadvance = g.xadvance;
        const int src = g.aliasOf >= 0 ? g.aliasOf : int(&g - b.glyphs.data());
        const GlyphBitmap& pix = b.glyphs[size_t(src)];
        auto it = place.find(src);
        if (it != place.end()) {
            const int pw = pix.page == 0 ? side : b.atlases[size_t(pix.page - 1)].w;
            const int ph = pix.page == 0 ? side : b.atlases[size_t(pix.page - 1)].h;
            const float invW = 1.0f / float(pw), invH = 1.0f / float(ph);
            c.glyph.u0 = it->second.first * invW;
            c.glyph.v0 = it->second.second * invH;         // top-down: v0 - верх глифа
            c.glyph.u1 = (it->second.first + pix.w) * invW;
            c.glyph.v1 = (it->second.second + pix.h) * invH;
            c.glyph.w  = float(pix.w);
            c.glyph.h  = float(pix.h);
            c.glyph.xoff = g.xoff;
            c.glyph.yoff = g.yoff;
            c.glyph.page = uint16_t(pix.page);
        }
        font.characters.push_back(c);
    }
    std::sort(font.characters.begin(), font.characters.end(),
              [](const IO::FontCharacter& x, const IO::FontCharacter& y) { return x.codepoint < y.codepoint; });

    for (const auto& [pair, amount] : kern)
        if (amount != 0.0f) font.kerning.push_back({ pair.first, pair.second, amount });

    for (const auto& at : b.atlases)
        font.spriteAtlases.push_back({ at.ref, uint32_t(at.w), uint32_t(at.h) });

    font.atlasTexture.format = rgba ? IO::TextureFormat::RGBA8 : IO::TextureFormat::R8;
    if (side > 0) {
        font.atlasTexture.width  = uint32_t(side);
        font.atlasTexture.height = uint32_t(side);
        font.atlasTexture.AddLevel(atlas);
    }

    std::string why;
    out.blob = IO::WriteFontData(font, &why);
    if (out.blob.empty()) { err = why; return false; }

    out.atlasW  = side;
    out.atlasH  = side;
    out.rgba    = rgba;
    out.glyphs  = font.characters.size();
    out.kerning = font.kerning.size();
    return true;
}

} // namespace Fire2D::Fontc
