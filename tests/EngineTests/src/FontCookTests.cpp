// FontCookTests - .fnt v3, запечённые НАСТОЯЩИМ Fire2DFontc при билде из
// tests/EngineTests/fonts (FIRE2D_TEST_FONT_OUT). Без GPU: данные шрифта
// (IO::ReadFontData) + запись обратно байт в байт (IO::WriteFontData).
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

#include "Fire2D/IO/Font/FontSerialization.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace Fire2D;
using Graphics::FontGlyph;
using Graphics::FontType;

namespace {

struct CookedFont {
    bool ok = false;
    std::vector<uint8_t> file;
    IO::FontData d;
    std::map<uint32_t, FontGlyph> glyphs;
    std::map<std::pair<uint32_t, uint32_t>, float> kerning;

    bool Rgba() const { return d.atlasTexture.format == IO::TextureFormat::RGBA8; }
    // Texel глифа (x, y от его верхнего левого угла) - канал c.
    uint8_t Texel(const FontGlyph& g, int x, int y, int c = 0) const {
        const auto& t   = d.atlasTexture;
        const int   bpp = Rgba() ? 4 : 1;
        const int   ax  = int(std::lround(g.u0 * t.width)) + x;
        const int   ay  = int(std::lround(g.v0 * t.height)) + y;
        return t.Level(0)[(size_t(ay) * t.width + ax) * bpp + c];
    }
};

std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

CookedFont Load(const std::string& path) {
    CookedFont f;
    f.file = ReadFile(path);
    std::string error;
    f.ok = IO::ReadFontData(f.file.data(), f.file.size(), f.d, &error);
    if (!f.ok) { std::printf("    %s: %s\n", path.c_str(), error.c_str()); return f; }
    for (const auto& c : f.d.characters) f.glyphs[c.codepoint] = c.glyph;
    for (const auto& k : f.d.kerning) f.kerning[{ k.first, k.second }] = k.amount;
    return f;
}

// Флаги шрифта: пиксельный, свой атлас RGBA (иначе R8 - тонируемый).
bool Flags(const CookedFont& f, bool pixel, bool rgba) { return f.d.pixel == pixel && f.Rgba() == rgba; }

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
            CHECK(f.d.type == FontType::Bitmap);
            CHECK(Flags(f, true, false));                 // R8 (тонируемый) + pixel
            CHECK(f.d.baseSize == 5.0f);                        // высота клетки
            CHECK(f.d.ascent == 5.0f && f.d.descent == 0.0f);    // baseline 5 - низ клетки
            CHECK(f.d.lineGap == 1.0f);                          // строка = клетка + 1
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
            CHECK(f.d.type == FontType::Bitmap);
            CHECK(Flags(f, false, true));                  // цвета сохранены, filter linear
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
            CHECK(f.d.type == FontType::Bitmap);
            CHECK(Flags(f, true, false));                 // smooth=0, одноцветный -> R8
            CHECK(f.d.baseSize == 8.0f);                        // lineHeight
            CHECK(f.d.ascent == 7.0f && f.d.descent == -1.0f);   // base 7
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
            CHECK(f.d.type == FontType::Bitmap);
            CHECK(Flags(f, true, false));                      // атлас с filter nearest
            CHECK(!f.d.HasOwnAtlas() && f.d.atlasTexture.width == 0);
            CHECK(f.d.spriteAtlases.size() == 1);
            if (f.d.spriteAtlases.size() == 1) CHECK(f.d.spriteAtlases[0].path == "MiniSprites" && f.d.spriteAtlases[0].width == 13 && f.d.spriteAtlases[0].height == 5);
            // Файл = заголовок + глифы + кернинг + таблица атласов + путь, ни одного пикселя.
            CHECK(f.file.size() == sizeof(IO::FntHeader) + f.glyphs.size() * sizeof(IO::FntGlyph) +
                                   f.kerning.size() * sizeof(IO::FntKerning) + sizeof(IO::FntAtlasRef) +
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
            CHECK(f.d.type == FontType::Bitmap && Flags(f, true, false));   // свой атлас R8
            CHECK(f.d.atlasTexture.width == 64 && f.d.HasOwnAtlas());          // лист + картинка
            CHECK(f.d.spriteAtlases.size() == 2);
            if (f.d.spriteAtlases.size() == 2) {
                CHECK(f.d.spriteAtlases[0].path == "MiniSprites" && f.d.spriteAtlases[0].width == 13 && f.d.spriteAtlases[0].height == 5);
                CHECK(f.d.spriteAtlases[1].path == "Items" && f.d.spriteAtlases[1].width == 6 && f.d.spriteAtlases[1].height == 6);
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
            CHECK(f.d.type == FontType::Bitmap);
            CHECK(Flags(f, true, false));
            CHECK(f.d.baseSize == 16.0f);
            CHECK(f.kerning.size() > 10);                        // kern-таблица Arial
            bool binary = true;
            for (uint8_t v : f.d.atlasTexture.Level(0)) if (v != 0 && v != 255) { binary = false; break; }
            CHECK_MSG(binary, "TTF bitmap (filter nearest): coverage is thresholded (no anti-aliasing)");
            if (f.glyphs.count('A')) CHECK(std::floor(f.glyphs.at('A').xadvance) == f.glyphs.at('A').xadvance);
        }
        const CookedFont sdf = Load(out + "/ArialSdf.fnt");
        CHECK(sdf.ok);
        if (sdf.ok) {
            CHECK(sdf.d.type == FontType::Sdf && Flags(sdf, false, false));
            CHECK(sdf.d.sdfPadding == 4);
            CHECK(sdf.d.atlasTexture.width <= 512);                      // атлас по размеру, не фиксированный
        }
    }
#endif

    // ---------- Чтение / запись ----------
    {
        for (const char* name : { "MiniMono", "MiniColor", "MiniMonospace", "MiniBm", "MiniSprite", "MiniHybrid" }) {
            const CookedFont f = Load(out + "/" + name + ".fnt");
            CHECK_MSG(f.ok && IO::WriteFontData(f.d) == f.file, name);   // запись = файл тула байт в байт
        }
        // Буфер файла уходит в атлас без копии.
        std::vector<uint8_t> bytes = ReadFile(out + "/MiniMono.fnt");
        const uint8_t* buffer = bytes.data();
        IO::FontData moved;
        CHECK(IO::ReadFontData(std::move(bytes), moved) && moved.atlasTexture.storage.data() == buffer);
        CHECK(moved.atlasTexture.Level(0).data() > buffer);

        const CookedFont mono = Load(out + "/MiniMono.fnt");
        std::string error;
        IO::FontData broken;
        std::vector<uint8_t> cut(mono.file.begin(), mono.file.end() - 1);
        CHECK(!IO::ReadFontData(cut.data(), cut.size(), broken, &error) &&
              error.find("truncated") != std::string::npos);
        std::vector<uint8_t> old = mono.file;
        old[8] = 2;                                                   // version 2
        CHECK(!IO::ReadFontData(old.data(), old.size(), broken, &error) &&
              error.find("re-cook") != std::string::npos);
        CHECK(!IO::ReadFontData(mono.file.data(), 10, broken));      // меньше заголовка

        IO::FontData bad = mono.d;
        bad.characters[0].glyph.page = 1;                             // атласов спрайтов нет
        CHECK(!bad.IsValid(&error) && IO::WriteFontData(bad).empty());
        bad = mono.d;
        bad.characters.push_back(bad.characters[0]);                  // символ дважды
        CHECK(!bad.IsValid(&error) && error.find("duplicate") != std::string::npos);
        bad = mono.d;
        bad.type = FontType::Sdf;
        bad.spriteAtlases.push_back({ "Hud", 8, 8 });                 // SDF - только свой атлас
        CHECK(!bad.IsValid());
    }
#endif
    // ---------- Шрифт, собранный кодом ----------
    {
        IO::FontData d;
        d.type     = FontType::Bitmap;
        d.baseSize = 8.0f; d.ascent = 7.0f; d.descent = -1.0f;
        d.pixel    = true;
        d.spriteAtlases.push_back({ "Hud", 16, 8 });                  // глифы - из атласа спрайтов
        IO::FontCharacter c;
        c.codepoint = '1';
        c.glyph     = { 0.0f, 0.0f, 0.5f, 1.0f, 8.0f, 8.0f, 0.0f, -7.0f, 9.0f, 1 };
        d.characters.push_back(c);
        d.kerning.push_back({ '1', '1', -1.0f });
        const std::vector<uint8_t> file = IO::WriteFontData(d);
        IO::FontData back;
        CHECK(!file.empty() && IO::IsSerializedFont(file.data(), file.size()));
        CHECK(IO::ReadFontData(file.data(), file.size(), back));
        CHECK(!back.HasOwnAtlas() && back.IsColored() && back.pixel);
        CHECK(back.spriteAtlases.size() == 1 && back.spriteAtlases[0].path == "Hud" &&
              back.spriteAtlases[0].width == 16);
        CHECK(back.characters.size() == 1 && back.characters[0].glyph.page == 1 &&
              back.characters[0].glyph.xadvance == 9.0f);
        CHECK(back.kerning.size() == 1 && back.kerning[0].amount == -1.0f);
        CHECK(IO::WriteFontData(back) == file);
    }
#if !defined(FIRE2D_TEST_FONT_OUT)
    std::printf("    (Fire2DFontc not built - font cook fixtures skipped)\n");
#endif
}
