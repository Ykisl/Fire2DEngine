#pragma once

// Разобранная декларация .font. Первая строка - тип шрифта:
//   type sdf     - SDF из TTF/OTF (source): любой размер и поворот
//   type bitmap  - растр; источники глифов - в любом сочетании:
//                    source "x.ttf"                  TTF/OTF          } пиксели копируются
//                    bmfont "x.fnt"                  BMFont (text)    } в свой атлас
//                    sheet "x.png" { ... }           лист глифов      } шрифта
//                    glyph "c" image "x.png"         отдельная картинка }
//                    atlas "x.spriteatlas" { ... }   атлас спрайтов: пиксели не
//                                                    копируются, глифы рисуются
//                                                    текстурой атласа

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Fire2D::Fontc {

enum class FontType { Unset, Sdf, Bitmap };
enum class ColorMode { Auto, Mono, Keep };
enum class Filter { Default, Nearest, Linear };

// Глиф: `glyph "j" offset -1 0 advance 3` - поправка где угодно; внутри sheet /
// atlas { } ещё и своя рамка `rect X Y W H`, внутри atlas { } - `sprite "name"`
// (прямоугольник спрайта атласа); на верхнем уровне - `image "x.png"`.
struct GlyphOverride {
    uint32_t    codepoint = 0;
    bool        hasRect = false;
    int         rx = 0, ry = 0, rw = 0, rh = 0;
    std::string sprite;
    std::string image;
    int         dx = 0, dy = 0;            // сдвиг (пиксели, y вниз)
    std::optional<int> advance;
    int         line = 0;
};

// Сетка: `grid W H [offset X Y] [spacing X Y]`, за ней `chars "..."` - символы
// по клеткам слева направо, сверху вниз (несколько chars подряд продолжают
// друг друга). Новая grid - новая сетка той же картинки.
struct GridSection {
    int cellW = 0, cellH = 0;
    int offsetX = 0, offsetY = 0;
    int spacingX = 0, spacingY = 0;
    std::vector<uint32_t> chars;
    int line = 0;
};

// Блок sheet "x.png" { } (картинка) или atlas "x.spriteatlas" { } (атлас).
struct Sheet {
    std::string path;
    std::vector<GridSection>   grids;
    std::optional<int>         baseline;   // строка базовой линии от верха клетки
    std::vector<GlyphOverride> glyphs;     // rect / sprite / offset / advance
    int line = 0;
};

struct Kern {
    uint32_t first = 0, second = 0;
    int      amount = 0;
};

// Где встретилась директива - для проверки "подходит ли она типу".
struct DirectiveUse {
    std::string name;
    int         line = 0;
};

struct FontAsset {
    std::string name;
    FontType    type = FontType::Unset;

    // --- TTF (sdf / bitmap) ---
    std::string ttfPath;
    float  pixelSize   = 64.0f;
    int    padding     = 6;                // SDF spread
    bool   ttfKerning  = true;
    struct Range { uint32_t first, last; };
    std::vector<Range>    ranges;
    std::vector<uint32_t> explicitChars;

    // --- bitmap: остальные источники ---
    std::string                bmfontPath;
    std::vector<Sheet>         sheets;     // свой атлас
    std::vector<Sheet>         atlases;    // заимствованные страницы
    std::vector<GlyphOverride> images;     // glyph "c" image "x.png" - свой атлас

    // --- Общие ---
    int  maxSize = 4096;                   // макс. сторона своего атласа
    std::optional<int> baseline;           // листы: дефолт = высота клетки
    std::optional<int> letterSpacing;      // листы: дефолт 1 (пропорц.) / 0 (моно)
    std::optional<int> spaceWidth;         // листы: дефолт ~ половина клетки
    std::optional<int> lineHeight;         // перекрывает метрики источника
    bool      proportional = true;
    ColorMode color        = ColorMode::Auto;
    Filter    filter       = Filter::Default;
    bool      caseFallback = false;
    std::vector<Kern>          kerns;      // ручной кернинг
    std::vector<GlyphOverride> glyphs;     // поправки offset/advance любого глифа

    std::vector<DirectiveUse>  uses;
};

// Разбор текста .font. false - ошибка, err заполнен (с номером строки).
bool ParseFontAsset(const std::string& text, FontAsset& out, std::string& err);

// "sdf" / "bitmap".
const char* FontKindName(const FontAsset& a);
// Источники для лога: "TTF + sheet + 2 atlases + 1 image".
std::string FontSourcesText(const FontAsset& a);

// UTF-8 → кодовые точки.
void DecodeUtf8(const std::string& s, std::vector<uint32_t>& out);

// Символ для сообщений: 'Ж' (в кавычках, UTF-8).
std::string CharName(uint32_t cp);

} // namespace Fire2D::Fontc
