// FontCookTests - .fnt v3, запечённые НАСТОЯЩИМ Fire2DFontc при билде из
// tests/EngineTests/fonts (FIRE2D_TEST_FONT_OUT). Без GPU: читаем blob напрямую.
//   MiniMono      - лист, одноцветный -> R8 + pixel, кернинг, case_fallback, glyph advance
//   MiniColor     - цветной глиф -> RGBA; filter linear -> не pixel
//   MiniMonospace - proportional false: глиф = клетка
//   MiniBm        - импорт BMFont (text), smooth=0 -> pixel, кернинг
//   MiniSprite    - все глифы из атласа MiniSprites: своих пикселей нет, UV - в
//                   текстуре атласа (клетка картинки + спрайты по имени)
//   MiniHybrid    - гибрид: два атласа спрайтов (страницы 1, 2) + лист и
//                   отдельная картинка (свой атлас, страница 0)
//   ArialPixel    - TTF как bitmap (только если в системе есть Arial)
// Рантайм Font / вёрстка / пиксели на экране - RenderTests (Text).

#include "TestHarness.h"

#include "Fire2D/Graphics/Text/FontBinary.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace Fire2D::Graphics;

namespace {

struct CookedFont {
    bool ok = false;
    FontBinaryHeader h{};
    std::map<uint32_t, FontBinaryGlyph> glyphs;
    std::map<std::pair<uint32_t, uint32_t>, float> kerning;
    std::vector<uint8_t> atlas;        // свой атлас (страница 0)
    struct Ref { uint32_t w = 0, h = 0; std::string path; };
    std::vector<Ref> refs;             // атласы спрайтов (страницы 1..N)
    size_t fileSize = 0;
    int bpp = 1;

    // Texel глифа (x, y от его верхнего левого угла) - канал c.
    uint8_t Texel(const FontBinaryGlyph& g, int x, int y, int c = 0) const {
        const int ax = int(std::lround(g.u0 * h.atlasWidth)) + x;
        const int ay = int(std::lround(g.v0 * h.atlasHeight)) + y;
        return atlas[(size_t(ay) * h.atlasWidth + ax) * bpp + c];
    }
};

CookedFont Load(const std::string& path) {
    CookedFont f;
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> b{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    if (b.size() < sizeof(FontBinaryHeader)) return f;
    std::memcpy(&f.h, b.data(), sizeof f.h);
    if (std::memcmp(f.h.magic, kFontBinaryMagic, 8) != 0 || f.h.version != kFontBinaryVersion) return f;
    size_t off = sizeof f.h;
    for (uint32_t i = 0; i < f.h.glyphCount; ++i, off += sizeof(FontBinaryGlyph)) {
        FontBinaryGlyph g; std::memcpy(&g, b.data() + off, sizeof g);
        f.glyphs[g.codepoint] = g;
    }
    for (uint32_t i = 0; i < f.h.kerningCount; ++i, off += sizeof(FontBinaryKerning)) {
        FontBinaryKerning k; std::memcpy(&k, b.data() + off, sizeof k);
        f.kerning[{ k.first, k.second }] = k.amount;
    }
    f.fileSize = b.size();
    const size_t poolOff = off + f.h.atlasRefCount * sizeof(FontBinaryAtlasRef);
    if (poolOff + f.h.stringPoolSize > b.size()) return f;
    for (uint32_t i = 0; i < f.h.atlasRefCount; ++i, off += sizeof(FontBinaryAtlasRef)) {
        FontBinaryAtlasRef r; std::memcpy(&r, b.data() + off, sizeof r);
        f.refs.push_back({ r.width, r.height,
                           std::string(reinterpret_cast<const char*>(b.data() + poolOff + r.pathOffset), r.pathLength) });
    }
    off = poolOff + f.h.stringPoolSize;
    f.bpp = (f.h.flags & kFontFlag_RGBA) ? 4 : 1;
    f.atlas.assign(b.begin() + long(off), b.end());
    f.ok = f.atlas.size() == size_t(f.h.atlasWidth) * f.h.atlasHeight * f.bpp;
    return f;
}

} // namespace

void RunFontCookTests() {
    Test::Suite s("FontCook");
#if defined(FIRE2D_TEST_FONT_OUT)
    const std::string out = FIRE2D_TEST_FONT_OUT;

    // ---------- Лист, одноцветный ----------
    {
        const CookedFont f = Load(out + "/MiniMono.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap);
            CHECK(f.h.flags == kFontFlag_Pixel);                 // R8 (тонируемый) + pixel
            CHECK(f.h.pixelSize == 5.0f);                        // высота клетки
            CHECK(f.h.ascent == 5.0f && f.h.descent == 0.0f);    // baseline 5 - низ клетки
            CHECK(f.h.lineGap == 1.0f);                          // строка = клетка + 1
            CHECK(f.glyphs.size() == 6);                         // A B . + пробел + a b (case_fallback)
            if (f.glyphs.count('A') && f.glyphs.count('a') && f.glyphs.count('.') && f.glyphs.count(' ')) {
                const auto& A = f.glyphs.at('A');
                CHECK(A.w == 3.0f && A.h == 5.0f);               // обрезан до столбцов с пикселями
                CHECK(A.xoff == 0.0f && A.yoff == -5.0f);
                CHECK(A.xadvance == 4.0f);                       // ширина + letter_spacing 1
                const auto& a = f.glyphs.at('a');
                CHECK(a.u0 == A.u0 && a.v0 == A.v0 && a.xadvance == A.xadvance);   // алиас
                CHECK(f.glyphs.at('.').w == 1.0f);
                CHECK(f.glyphs.at('.').xadvance == 3.0f);        // glyph "." advance 3
                CHECK(f.glyphs.at(' ').w == 0.0f && f.glyphs.at(' ').xadvance == 2.0f);
                // Атлас top-down: верхний ряд 'A' - ".#.".
                CHECK(f.Texel(A, 0, 0) == 0 && f.Texel(A, 1, 0) == 255 && f.Texel(A, 2, 0) == 0);
                CHECK(f.Texel(A, 0, 2) == 255 && f.Texel(A, 1, 2) == 255);   // перекладина "###"
            }
            // kern "AB" + алиасы case_fallback: AB, Ab, aB, ab.
            CHECK(f.kerning.size() == 4);
            CHECK(f.kerning.count({ 'A', 'B' }) && f.kerning.at({ 'A', 'B' }) == -1.0f);
            CHECK(f.kerning.count({ 'a', 'b' }) && f.kerning.at({ 'a', 'b' }) == -1.0f);
            CHECK(f.kerning.count({ 'A', 'b' }) && f.kerning.count({ 'a', 'B' }));
        }
    }

    // ---------- Цветной лист ----------
    {
        const CookedFont f = Load(out + "/MiniColor.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap);
            CHECK(f.h.flags == kFontFlag_RGBA);                  // цвета сохранены, filter linear
            if (f.glyphs.count('.') && f.glyphs.count('A')) {
                const auto& d = f.glyphs.at('.');
                CHECK(f.Texel(d, 0, 4, 0) == 255 && f.Texel(d, 0, 4, 1) == 0 && f.Texel(d, 0, 4, 3) == 255);
                const auto& A = f.glyphs.at('A');
                CHECK(f.Texel(A, 1, 0, 1) == 255);               // белый остался белым
            }
        }
    }

    // ---------- Моноширинный ----------
    {
        const CookedFont f = Load(out + "/MiniMonospace.fnt");
        CHECK(f.ok);
        if (f.ok && f.glyphs.count('A') && f.glyphs.count('.')) {
            CHECK(f.glyphs.at('A').w == 4.0f);                   // вся клетка
            CHECK(f.glyphs.at('A').xadvance == 4.0f);            // клетка + spacing 0
            CHECK(f.glyphs.at('.').xadvance == 4.0f);            // узкий глиф - та же ширина
        }
    }

    // ---------- BMFont ----------
    {
        const CookedFont f = Load(out + "/MiniBm.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap);
            CHECK(f.h.flags == kFontFlag_Pixel);                 // smooth=0, одноцветный -> R8
            CHECK(f.h.pixelSize == 8.0f);                        // lineHeight
            CHECK(f.h.ascent == 7.0f && f.h.descent == -1.0f);   // base 7
            if (f.glyphs.count('A')) {
                const auto& A = f.glyphs.at('A');
                CHECK(A.w == 3.0f && A.h == 5.0f);
                CHECK(A.yoff == -5.0f);                          // yoffset 2 - base 7
                CHECK(A.xadvance == 4.0f);
                CHECK(f.Texel(A, 1, 0) == 255 && f.Texel(A, 0, 0) == 0);
            }
            CHECK(f.kerning.count({ 'A', 'A' }) && f.kerning.at({ 'A', 'A' }) == -1.0f);
        }
    }

    // ---------- Только атлас спрайтов: своих пикселей нет ----------
    {
        const CookedFont f = Load(out + "/MiniSprite.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap);
            CHECK(f.h.flags == kFontFlag_Pixel);                      // атлас с filter nearest
            CHECK(f.h.atlasWidth == 0 && f.h.atlasHeight == 0 && f.atlas.empty());
            CHECK(f.refs.size() == 1);
            if (f.refs.size() == 1) CHECK(f.refs[0].path == "MiniSprites" && f.refs[0].w == 13 && f.refs[0].h == 5);
            // Файл = заголовок + глифы + кернинг + таблица атласов + путь, ни одного пикселя.
            CHECK(f.fileSize == sizeof(FontBinaryHeader) + f.glyphs.size() * sizeof(FontBinaryGlyph) +
                                f.kerning.size() * sizeof(FontBinaryKerning) + sizeof(FontBinaryAtlasRef) +
                                std::string("MiniSprites").size());
            CHECK(f.glyphs.size() == 4);                              // A B ● + пробел
            auto px = [&](float u) { return int(std::lround(u * 13.0f)); };
            if (f.glyphs.count('A') && f.glyphs.count('B') && f.glyphs.count(0x25CF)) {
                const auto& A = f.glyphs.at('A');                     // клетка 0 картинки
                CHECK(A.page == 1);
                CHECK(px(A.u0) == 0 && px(A.u1) == 3 && A.v0 == 0.0f && A.v1 == 1.0f);
                CHECK(A.w == 3.0f && A.h == 5.0f && A.yoff == -5.0f && A.xadvance == 4.0f);
                const auto& B = f.glyphs.at('B');                     // спрайт letter_1 (x 4)
                CHECK(B.page == 1 && px(B.u0) == 4 && px(B.u1) == 7 && B.w == 3.0f);
                const auto& C = f.glyphs.at(0x25CF);                  // спрайт coin (x 8, 5x5)
                CHECK(C.page == 1 && px(C.u0) == 8 && px(C.u1) == 13 && C.w == 5.0f && C.xadvance == 6.0f);
            }
            CHECK(f.kerning.count({ 'A', 'B' }) && f.kerning.at({ 'A', 'B' }) == -1.0f);
        }
    }

    // ---------- Гибрид: два атласа + лист + отдельная картинка ----------
    {
        const CookedFont f = Load(out + "/MiniHybrid.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap && f.h.flags == kFontFlag_Pixel);   // свой атлас R8
            CHECK(f.h.atlasWidth == 64 && !f.atlas.empty());          // лист + картинка
            CHECK(f.refs.size() == 2);
            if (f.refs.size() == 2) {
                CHECK(f.refs[0].path == "MiniSprites" && f.refs[0].w == 13 && f.refs[0].h == 5);
                CHECK(f.refs[1].path == "Items" && f.refs[1].w == 6 && f.refs[1].h == 6);
            }
            auto page = [&](uint32_t cp) { return f.glyphs.count(cp) ? int(f.glyphs.at(cp).page) : -1; };
            CHECK(page('A') == 1 && page(0x25CF) == 1);               // MiniSprites
            CHECK(page(0x2665) == 2);                                 // Items
            CHECK(page('B') == 0 && page('.') == 0 && page(0x2605) == 0);   // свой атлас
            if (f.glyphs.count(0x2665)) {
                const auto& H = f.glyphs.at(0x2665);                  // heart: rect 1 1 5 5 в 6x6
                CHECK(int(std::lround(H.u0 * 6)) == 1 && int(std::lround(H.u1 * 6)) == 6 && H.w == 5.0f);
            }
            if (f.glyphs.count(0x2605) && f.glyphs.count('B')) {
                const auto& S = f.glyphs.at(0x2605);                  // Star.png 3x3: низ на базовой линии
                CHECK(S.w == 3.0f && S.h == 3.0f && S.yoff == -3.0f);
                CHECK(f.Texel(S, 1, 0) == 255 && f.Texel(S, 0, 0) == 0);     // ".#." в своём атласе
                const auto& B = f.glyphs.at('B');                     // клетка 1 листа MiniMono
                CHECK(B.w == 3.0f && f.Texel(B, 0, 0) == 255 && f.Texel(B, 2, 0) == 0);   // "##."
            }
        }
    }

#if defined(FIRE2D_TEST_FONT_TTF)
    // ---------- TTF как bitmap ----------
    {
        const CookedFont f = Load(out + "/ArialPixel.fnt");
        CHECK(f.ok);
        if (f.ok) {
            CHECK(f.h.type == kFontType_Bitmap);
            CHECK(f.h.flags == kFontFlag_Pixel);
            CHECK(f.h.pixelSize == 16.0f);
            CHECK(f.kerning.size() > 10);                        // kern-таблица Arial
            bool binary = true;
            for (uint8_t v : f.atlas) if (v != 0 && v != 255) { binary = false; break; }
            CHECK_MSG(binary, "TTF bitmap (filter nearest): coverage is thresholded (no anti-aliasing)");
            if (f.glyphs.count('A')) CHECK(std::floor(f.glyphs.at('A').xadvance) == f.glyphs.at('A').xadvance);
        }
        const CookedFont sdf = Load(out + "/ArialSdf.fnt");
        CHECK(sdf.ok);
        if (sdf.ok) {
            CHECK(sdf.h.type == kFontType_Sdf && sdf.h.flags == 0u);
            CHECK(sdf.h.sdfPadding == 4);
            CHECK(sdf.h.atlasWidth <= 512);                      // атлас по размеру, не фиксированный
        }
    }
#endif
#else
    std::printf("    (Fire2DFontc not built - font cook fixtures skipped)\n");
#endif
}
