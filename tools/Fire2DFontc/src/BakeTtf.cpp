// TTF/OTF через stb_truetype:
//   type sdf                     - signed distance field (масштабируется без потери чёткости)
//   type bitmap                  - растр с жёстким порогом + целые метрики: пиксельные
//                                  TTF (Press Start 2P, m5x7, ...) при pixel_size =
//                                  их родной размер (filter nearest - дефолт)
//   type bitmap + filter linear  - сглаженный растр под pixel_size (чётко ровно в этом размере)
// Кернинг - из таблицы kern; без неё (GPOS-шрифты) - попарно, если глифов немного.

#include "FontBuild.h"

#include "stb_truetype.h"

#include <cmath>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace Fire2D::Fontc {

namespace {

std::vector<uint8_t> ReadAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return {};
    const std::streamoff size = f.tellg();
    std::vector<uint8_t> b(static_cast<size_t>(size > 0 ? size : 0));
    f.seekg(0);
    if (!b.empty()) f.read(reinterpret_cast<char*>(b.data()), size);
    return b;
}

} // namespace

bool BakeTtf(const FontAsset& a, const fs::path& assetDir, FontBuild& out, std::string& err) {
    fs::path path(a.ttfPath);
    if (path.is_relative()) path = assetDir / path;
    std::vector<uint8_t> ttf = ReadAll(path);
    if (ttf.empty()) { err = "cannot read font file '" + path.string() + "'"; return false; }
    out.deps.push_back(path);

    stbtt_fontinfo fi;
    if (!stbtt_InitFont(&fi, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
        err = "'" + path.string() + "' is not a TTF/OTF font"; return false;
    }
    const float scale = stbtt_ScaleForPixelHeight(&fi, a.pixelSize);
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&fi, &ascent, &descent, &lineGap);

    out.sdf        = a.type == FontType::Sdf;
    const bool pixel = !out.sdf && a.filter != Filter::Linear;
    out.pixel      = pixel;
    out.sdfPadding = out.sdf ? a.padding : 0;
    out.baseSize   = a.pixelSize;
    out.ascent     = ascent * scale;
    out.descent    = descent * scale;
    out.lineGap    = lineGap * scale;
    if (pixel) {
        out.ascent  = std::round(out.ascent);
        out.descent = std::round(out.descent);
        out.lineGap = std::round(out.lineGap);
    }

    // Набор кодовых точек без дублей, в порядке объявления.
    std::vector<uint32_t> cps;
    std::unordered_set<uint32_t> seen;
    auto add = [&](uint32_t cp) { if (seen.insert(cp).second) cps.push_back(cp); };
    for (const auto& r : a.ranges) for (uint32_t c = r.first; c <= r.last; ++c) add(c);
    for (uint32_t c : a.explicitChars) add(c);

    const unsigned char onedge = 128;
    const float distScale = a.padding > 0 ? float(onedge) / float(a.padding) : 1.0f;
    int missing = 0;                                // из range'ей - числом
    std::string missingChars;                       // из chars "..." - поимённо
    std::unordered_set<uint32_t> asked(a.explicitChars.begin(), a.explicitChars.end());
    std::unordered_map<int, std::vector<uint32_t>> byGlyphIndex;   // для kern-таблицы

    for (uint32_t cp : cps) {
        const int gi = stbtt_FindGlyphIndex(&fi, int(cp));
        if (gi == 0 && cp != ' ') {                    // нет в шрифте - не печём .notdef
            if (asked.count(cp)) missingChars += (missingChars.empty() ? "" : " ") + CharName(cp);
            else ++missing;
            continue;
        }
        byGlyphIndex[gi].push_back(cp);

        GlyphBitmap g;
        g.codepoint = cp;
        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&fi, gi, &adv, &lsb);
        g.xadvance = adv * scale;
        if (pixel) g.xadvance = std::round(g.xadvance);

        int w = 0, h = 0, xoff = 0, yoff = 0;
        unsigned char* bits = out.sdf
            ? stbtt_GetGlyphSDF(&fi, scale, gi, a.padding, onedge, distScale, &w, &h, &xoff, &yoff)
            : stbtt_GetGlyphBitmap(&fi, 0, scale, gi, &w, &h, &xoff, &yoff);
        if (bits && w > 0 && h > 0) {
            g.w = w; g.h = h;
            g.xoff = float(xoff); g.yoff = float(yoff);
            g.rgba.resize(size_t(w) * h * 4);
            for (int i = 0; i < w * h; ++i) {
                uint8_t v = bits[i];
                if (pixel) v = v >= 128 ? 255 : 0;
                g.rgba[size_t(i) * 4 + 0] = 255;
                g.rgba[size_t(i) * 4 + 1] = 255;
                g.rgba[size_t(i) * 4 + 2] = 255;
                g.rgba[size_t(i) * 4 + 3] = v;
            }
        }
        if (bits) {
            if (out.sdf) stbtt_FreeSDF(bits, nullptr);
            else         stbtt_FreeBitmap(bits, nullptr);
        }
        out.glyphs.push_back(std::move(g));
    }
    if (!missingChars.empty())
        out.warnings.push_back("chars not in the font (skipped): " + missingChars);
    if (missing > 0)
        out.warnings.push_back(std::to_string(missing) + " characters of the ranges are not in the font (skipped)");

    // --- Кернинг ------------------------------------------------------------
    if (a.ttfKerning) {
        auto addPair = [&](uint32_t c1, uint32_t c2, int unscaled) {
            float k = unscaled * scale;
            if (pixel) k = std::round(k);
            if (std::fabs(k) >= 0.01f) out.kerning.push_back({ c1, c2, k });
        };
        const int tableLen = stbtt_GetKerningTableLength(&fi);
        if (tableLen > 0) {
            std::vector<stbtt_kerningentry> table(static_cast<size_t>(tableLen));
            stbtt_GetKerningTable(&fi, table.data(), tableLen);
            for (const auto& e : table) {
                auto i1 = byGlyphIndex.find(e.glyph1), i2 = byGlyphIndex.find(e.glyph2);
                if (i1 == byGlyphIndex.end() || i2 == byGlyphIndex.end()) continue;
                for (uint32_t c1 : i1->second) for (uint32_t c2 : i2->second) addPair(c1, c2, e.advance);
            }
        } else if (out.glyphs.size() <= 1500) {
            // GPOS-кернинг (таблицы kern нет): попарный опрос.
            for (const auto& g1 : out.glyphs)
                for (const auto& g2 : out.glyphs)
                    if (int k = stbtt_GetCodepointKernAdvance(&fi, int(g1.codepoint), int(g2.codepoint)))
                        addPair(g1.codepoint, g2.codepoint, k);
        } else {
            out.notes.push_back("font has no 'kern' table and > 1500 glyphs - GPOS kerning skipped");
        }
    }
    return true;
}

} // namespace Fire2D::Fontc
