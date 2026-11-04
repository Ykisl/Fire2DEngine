// Fire2DAtlasc - пёкет text .spriteatlas в .fsa + .ftex (атласная
// картинка) пару. Использует stb_image для decode source PNG и
// stb_rect_pack для bin-packing'а.
//
// Source synatax (TOML-ish, аналог .font / .manifest):
//
//   spriteatlas "ui" {
//       padding  2          // px gutter между sprites
//       extrude  0          // edge-bleed N px (pixel-art flicker fix; см. ниже)
//       max_size 2048       // max side атласа
//
//       // Опционально: default pivot для всех sprites (0..1, Y вверх).
//       // Без него default = 0.5 0.5 (центр).
//       default_pivot 0.5 0.0   // bottom-center
//
//       // Вариант 1 - explicit sprite list; pivot опционально (override default):
//       sprite "Button"  "Sprites/button.png"
//       sprite "Icon_HP" "Sprites/hp.png"           pivot 0.5 1.0
//
//       // Вариант 2 - auto-scan source dir (берёт все .png/.jpg/.tga):
//       source "Sprites/ui/"   // путь относительно .spriteatlas файла
//
//       // Override pivot для конкретного имени (работает и с source-scanned,
//       // и с explicit). Имя - то же что у sprite/file stem.
//       pivot "Logo" 0.5 0.5
//   }
//
// Готовый атлас (одна картинка, спрайты описаны прямоугольниками - Unity
// Sprite Mode: Multiple). Координаты - ПИКСЕЛИ картинки, (0,0) = левый
// ВЕРХНИЙ угол, как в PNG / Aseprite / TexturePacker:
//
//   spriteatlas "hero" {
//       image "hero_sheet.png"                    // путь от .spriteatlas
//       sprite "idle" rect 0 0 32 32              // x y w h
//       sprite "hit"  rect 32 0 32 32 pivot 0.5 0.0
//       // Нарезка сеткой (Unity Grid By Cell Size): клетки слева направо,
//       // сверху вниз, имена <prefix>_<номер клетки> (с 0). Полностью
//       // прозрачные клетки пропускаются (номер за ними не сдвигается).
//       grid "run" 32 32  offset 0 32  spacing 0 0  count 6  pivot 0.5 0.0
//       //                [keep_empty] - не пропускать пустые клетки
//       repack false     // default: картинка идёт в атлас как есть (UV по
//                        // прямоугольникам). true - нарезанные спрайты
//                        // перепаковываются (padding/extrude работают, можно
//                        // смешивать с sprite "n" "file.png" и source).
//   }
//
// Output:
//   <out_dir>/<name>.fsa             - F2DA blob (sprite info + texture ref)
//   <out_dir>/<name>_atlas.ftex   - F2DT blob (атласная картинка RGBA8)
//
// CLI:
//   Fire2DAtlasc --input <file.spriteatlas>
//                --output-fsa     <name.fsa>
//                --output-texture <name_atlas.ftex>
//                --texture-uri    <stem-в-.fres-после-strip-ext, default basename>
//                [--depfile <path>]   Make-style: прочитанные картинки + папки source
//                [--verbose]

#include "Fire2D/IO/SpriteAtlas/Fsa.h"
#include "Fire2D/IO/SpriteAtlas/FsaHeader.h"
#include "Fire2D/IO/SpriteAtlas/FsaSpriteEntry.h"
#include "Fire2D/IO/Texture/Texture.h"
#include "Fire2D/IO/Texture/TextureFlags.h"
#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/IO/Texture/TextureHeader.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_RECT_PACK_IMPLEMENTATION
#include "stb_rect_pack.h"

#include "Fire2D/IO/Image/PngDecode.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

struct CliArgs {
    fs::path    input;
    fs::path    outFsa;
    fs::path    outTexture;
    std::string textureUri;          // что записать в .fsa как texture path
    fs::path    depfile;             // optional: Make-style зависимости для CMake DEPFILE
    bool        verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DAtlasc - compile .spriteatlas into .fsa + .ftex\n\n"
        "Usage:\n"
        "  Fire2DAtlasc --input <file.spriteatlas>\n"
        "               --output-fsa     <out.fsa>\n"
        "               --output-texture <out.ftex>\n"
        "               [--texture-uri <stem>]   default = stem of --output-texture\n"
        "               [--depfile <path>]\n"
        "               [--verbose]\n";
}

bool ParseCli(int argc, char** argv, CliArgs& out) {
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::cerr << "Missing " << what << "\n"; return nullptr; }
            return argv[++i];
        };
        if      (a == "--input")           { auto v = next(a.data()); if (!v) return false; out.input      = v; }
        else if (a == "--output-fsa")      { auto v = next(a.data()); if (!v) return false; out.outFsa     = v; }
        else if (a == "--output-texture")  { auto v = next(a.data()); if (!v) return false; out.outTexture = v; }
        else if (a == "--texture-uri")     { auto v = next(a.data()); if (!v) return false; out.textureUri = v; }
        else if (a == "--depfile")         { auto v = next(a.data()); if (!v) return false; out.depfile    = v; }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.outFsa.empty() || out.outTexture.empty()) {
        PrintUsage(); return false;
    }
    if (out.textureUri.empty()) {
        // По умолчанию = stem .ftex файла (например "ui_atlas").
        out.textureUri = out.outTexture.stem().generic_string();
    }
    return true;
}

// --- Простой токенизатор (line-based) ----------------------------------------
// Поддержка: identifiers, "quoted strings", { }, comments //.

struct ParsedDecl {
    struct Pair { std::string key; std::string value; };
    struct Sprite {
        std::string name;
        std::string path;
        // NaN = inline pivot не задан, использовать default или named override.
        float       pivotX = std::numeric_limits<float>::quiet_NaN();
        float       pivotY = std::numeric_limits<float>::quiet_NaN();
    };

    int                  padding         = 2;
    // Extrude (edge bleed): размножить N краевых пикселей спрайта НАРУЖУ в
    // gutter. UV по-прежнему указывают строго на спрайт - но выборка чуть
    // за границей (sub-pixel позиция, scale, Linear-фильтр, mip) попадает в
    // копию кромки, а не в прозрачность/соседний спрайт. Это убирает
    // flicker/окантовку на pixel-art'е. Рекомендуемый pixel-art рецепт:
    // `inset false` + `extrude 1` (или 2 при сильном upscale) + Nearest.
    // extrude 0 (default) = старое поведение, байт-в-байт совместимо.
    int                  extrude         = 0;
    int                  maxSize         = 2048;
    // Half-texel inset UV (защита от bleeding при Linear-фильтрации).
    // Для pixel-art (Nearest + padding >= 1) выключать: inset сжимает
    // выборку 32px-арта до 31 texel'а - крайние ряды пикселей рисуются
    // полуширины ("персонаж обрезан снизу на полпикселя"). С extrude inset
    // обычно не нужен вовсе - bleed решает ту же задачу без обрезки кромки.
    bool                 insetUv         = true;
    float                defaultPivotX   = 0.5f;
    float                defaultPivotY   = 0.5f;
    std::vector<Sprite>  sprites;        // explicit
    std::string          sourceDir;      // optional auto-scan
    // pivot "name" X Y → override по имени (для source-scanned и explicit).
    std::unordered_map<std::string, std::pair<float, float>> pivotOverrides;

    // --- Готовый атлас: image + прямоугольники / сетка ---------------------
    struct RectSprite {
        std::string name;
        int         x = 0, y = 0, w = 0, h = 0;   // пиксели, (0,0) = верх-лево
        float       pivotX = std::numeric_limits<float>::quiet_NaN();
        float       pivotY = std::numeric_limits<float>::quiet_NaN();
    };
    struct Grid {
        std::string prefix;
        int         cellW = 0, cellH = 0;
        int         offsetX = 0, offsetY = 0;
        int         spacingX = 0, spacingY = 0;
        int         count = -1;                   // -1 = все клетки
        bool        keepEmpty = false;
        float       pivotX = std::numeric_limits<float>::quiet_NaN();   // на все клетки
        float       pivotY = std::numeric_limits<float>::quiet_NaN();
    };
    std::string             imagePath;   // пусто - обычный режим (пакуем файлы)
    bool                    repack = false;
    std::vector<RectSprite> rects;
    std::vector<Grid>       grids;
};

std::vector<std::string> TokenizeLine(std::string_view line) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        if (c == '/' && i + 1 < line.size() && line[i+1] == '/') break;
        if (c == '{' || c == '}') { out.push_back(std::string(1, c)); ++i; continue; }
        if (c == '"') {
            std::string s; ++i;
            while (i < line.size() && line[i] != '"') { s.push_back(line[i]); ++i; }
            if (i < line.size()) ++i;
            out.push_back("\"" + s + "\"");
        } else {
            std::string s;
            while (i < line.size()) {
                const char ch = line[i];
                if (ch == ' ' || ch == '\t' || ch == '\r') break;
                if (ch == '/' && i + 1 < line.size() && line[i+1] == '/') break;
                if (ch == '{' || ch == '}' || ch == '"') break;
                s.push_back(ch); ++i;
            }
            if (!s.empty()) out.push_back(std::move(s));
        }
    }
    return out;
}

std::string StripQuotes(const std::string& tok) {
    if (tok.size() >= 2 && tok.front() == '"' && tok.back() == '"')
        return tok.substr(1, tok.size() - 2);
    return tok;
}

bool ParseDecl(const std::string& src, ParsedDecl& out, std::string& err) {
    std::istringstream stream(src);
    std::string line;
    std::vector<std::string> tokens;
    while (std::getline(stream, line)) {
        auto t = TokenizeLine(line);
        for (auto& tok : t) tokens.push_back(std::move(tok));
    }

    // Простой state-machine. Ожидаем: spriteatlas "name" { ... }
    std::size_t i = 0;
    if (i >= tokens.size() || tokens[i] != "spriteatlas") { err = "expected 'spriteatlas'"; return false; }
    ++i;
    if (i < tokens.size() && tokens[i].front() == '"') ++i; // skip "name" (info)
    if (i >= tokens.size() || tokens[i] != "{") { err = "expected '{'"; return false; }
    ++i;

    while (i < tokens.size() && tokens[i] != "}") {
        const std::string& key = tokens[i];

        if (key == "padding") {
            if (i + 1 >= tokens.size()) { err = "padding needs value"; return false; }
            out.padding = std::stoi(tokens[i + 1]);
            i += 2;
        } else if (key == "extrude") {
            if (i + 1 >= tokens.size()) { err = "extrude needs value"; return false; }
            out.extrude = std::max(0, std::stoi(tokens[i + 1]));
            i += 2;
        } else if (key == "max_size") {
            if (i + 1 >= tokens.size()) { err = "max_size needs value"; return false; }
            out.maxSize = std::stoi(tokens[i + 1]);
            i += 2;
        } else if (key == "inset") {
            if (i + 1 >= tokens.size()) { err = "inset needs true/false"; return false; }
            out.insetUv = (tokens[i + 1] != "false" && tokens[i + 1] != "0");
            i += 2;
        } else if (key == "source") {
            if (i + 1 >= tokens.size()) { err = "source needs value"; return false; }
            out.sourceDir = StripQuotes(tokens[i + 1]);
            i += 2;
        } else if (key == "default_pivot") {
            if (i + 2 >= tokens.size()) { err = "default_pivot needs X Y"; return false; }
            out.defaultPivotX = std::stof(tokens[i + 1]);
            out.defaultPivotY = std::stof(tokens[i + 2]);
            i += 3;
        } else if (key == "pivot") {
            // pivot "name" X Y - override по имени sprite'а.
            if (i + 3 >= tokens.size() || tokens[i + 1].empty() || tokens[i + 1].front() != '"') {
                err = "pivot needs \"name\" X Y";
                return false;
            }
            const std::string nm = StripQuotes(tokens[i + 1]);
            const float px = std::stof(tokens[i + 2]);
            const float py = std::stof(tokens[i + 3]);
            out.pivotOverrides[nm] = { px, py };
            i += 4;
        } else if (key == "image") {
            if (i + 1 >= tokens.size() || tokens[i + 1].front() != '"') {
                err = "image needs \"path\""; return false;
            }
            out.imagePath = StripQuotes(tokens[i + 1]);
            i += 2;
        } else if (key == "repack") {
            if (i + 1 >= tokens.size()) { err = "repack needs true/false"; return false; }
            out.repack = (tokens[i + 1] != "false" && tokens[i + 1] != "0");
            i += 2;
        } else if (key == "grid") {
            // grid "prefix" W H [offset X Y] [spacing X Y] [count N] [keep_empty] [pivot X Y]
            if (i + 3 >= tokens.size() || tokens[i + 1].front() != '"') {
                err = "grid needs \"prefix\" cellW cellH"; return false;
            }
            ParsedDecl::Grid g;
            g.prefix = StripQuotes(tokens[i + 1]);
            g.cellW  = std::stoi(tokens[i + 2]);
            g.cellH  = std::stoi(tokens[i + 3]);
            i += 4;
            while (i < tokens.size()) {
                const std::string& opt = tokens[i];
                if (opt == "offset" && i + 2 < tokens.size()) {
                    g.offsetX = std::stoi(tokens[i + 1]); g.offsetY = std::stoi(tokens[i + 2]); i += 3;
                } else if (opt == "spacing" && i + 2 < tokens.size()) {
                    g.spacingX = std::stoi(tokens[i + 1]); g.spacingY = std::stoi(tokens[i + 2]); i += 3;
                } else if (opt == "count" && i + 1 < tokens.size()) {
                    g.count = std::stoi(tokens[i + 1]); i += 2;
                } else if (opt == "keep_empty") {
                    g.keepEmpty = true; i += 1;
                } else if (opt == "pivot" && i + 2 < tokens.size() &&
                           !tokens[i + 1].empty() && tokens[i + 1].front() != '"') {
                    g.pivotX = std::stof(tokens[i + 1]); g.pivotY = std::stof(tokens[i + 2]); i += 3;
                } else {
                    break;
                }
            }
            out.grids.push_back(std::move(g));
        } else if (key == "sprite" && i + 2 < tokens.size() && tokens[i + 2] == "rect") {
            // sprite "name" rect X Y W H [pivot X Y] - прямоугольник в image.
            if (i + 6 >= tokens.size() || tokens[i + 1].front() != '"') {
                err = "sprite rect needs \"name\" rect X Y W H"; return false;
            }
            ParsedDecl::RectSprite r;
            r.name = StripQuotes(tokens[i + 1]);
            r.x = std::stoi(tokens[i + 3]); r.y = std::stoi(tokens[i + 4]);
            r.w = std::stoi(tokens[i + 5]); r.h = std::stoi(tokens[i + 6]);
            i += 7;
            if (i + 2 < tokens.size() && tokens[i] == "pivot" &&
                !tokens[i + 1].empty() && tokens[i + 1].front() != '"') {
                r.pivotX = std::stof(tokens[i + 1]);
                r.pivotY = std::stof(tokens[i + 2]);
                i += 3;
            }
            out.rects.push_back(std::move(r));
        } else if (key == "sprite") {
            if (i + 2 >= tokens.size()) { err = "sprite needs name and path"; return false; }
            ParsedDecl::Sprite s;
            s.name = StripQuotes(tokens[i + 1]);
            s.path = StripQuotes(tokens[i + 2]);
            i += 3;
            // Optional inline pivot: `sprite "n" "p" pivot X Y`. Различаем
            // от named-override (`pivot "n" X Y`) по тому, что следующий
            // token после "pivot" НЕ начинается с кавычки (= число).
            if (i + 2 < tokens.size() && tokens[i] == "pivot" &&
                !tokens[i + 1].empty() && tokens[i + 1].front() != '"')
            {
                s.pivotX = std::stof(tokens[i + 1]);
                s.pivotY = std::stof(tokens[i + 2]);
                i += 3;
            }
            out.sprites.push_back(std::move(s));
        } else {
            err = "unknown key: " + key;
            return false;
        }
    }
    return true;
}

// --- Source PNG load ---------------------------------------------------------

struct SourceImage {
    std::string name;
    int         w = 0;
    int         h = 0;
    std::vector<uint8_t> pixels; // RGBA8
    float       pivotX = 0.5f;   // resolved (default или explicit)
    float       pivotY = 0.5f;
};

bool LoadSourceImage(const fs::path& path, const std::string& name,
                      SourceImage& out, std::string& err) {
    // Read bytes, decode via single canonical DecodePng (returns top-down,
    // image-natural - engine convention). RHI слой компенсирует под native
    // UV каждого backend'а на upload'е.
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) { err = "cannot open " + path.string(); return false; }
    const auto sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> bytes(static_cast<std::size_t>(sz));
    if (sz > 0) f.read(reinterpret_cast<char*>(bytes.data()), sz);

    auto img = Fire2D::IO::DecodePng(bytes.data(), bytes.size());
    if (!img.ok()) {
        err = std::string("DecodePng: ") + (img.error ? img.error : "fail") +
              " (" + path.string() + ")";
        return false;
    }
    out.name = name;
    out.w    = (int)img.width;
    out.h    = (int)img.height;
    out.pixels = std::move(img.rgba);
    return true;
}

std::string StemOf(const fs::path& path) { return path.stem().generic_string(); }

// --- Packing -----------------------------------------------------------------

struct PackedAtlas {
    int                   width  = 0;
    int                   height = 0;
    std::vector<uint8_t>  pixels;            // RGBA8, w*h*4
    struct Placement {
        int         x, y, w, h;
        std::string name;
        float       pivotX, pivotY;
    };
    std::vector<Placement> placements;
};

bool PackImages(std::vector<SourceImage>&& images, int padding, int extrude,
                 int maxSize, PackedAtlas& out, std::string& err) {
    // Footprint спрайта в атласе = sprite + 2*extrude (bleed-кайма со всех
    // сторон) + padding (gutter, как раньше - добавляется один раз справа/
    // снизу, левый/верхний зазор даёт сосед). extrude == 0 → footprint ==
    // s.w + padding, поведение байт-в-байт как до фичи.
    const int margin = 2 * extrude + padding;

    // Подберём минимальный POT размер. Грубо: total area + 20%.
    uint64_t totalArea = 0;
    int maxW = 0, maxH = 0;
    for (const auto& s : images) {
        totalArea += uint64_t(s.w + margin) * (s.h + margin);
        if (s.w + margin > maxW) maxW = s.w + margin;
        if (s.h + margin > maxH) maxH = s.h + margin;
    }
    int side = 64;
    while (uint64_t(side) * side < totalArea * 6 / 5 || side < maxW || side < maxH) {
        side *= 2;
        if (side > maxSize) {
            err = "atlas exceeds max_size " + std::to_string(maxSize);
            return false;
        }
    }

    // stbrp pack.
    std::vector<stbrp_rect> rects;
    rects.reserve(images.size());
    for (std::size_t i = 0; i < images.size(); ++i) {
        stbrp_rect r{};
        r.id = (int)i;
        r.w  = images[i].w + margin;
        r.h  = images[i].h + margin;
        rects.push_back(r);
    }

    // Itera: пробуем pack, увеличиваем side если не влез.
    while (true) {
        stbrp_context ctx;
        std::vector<stbrp_node> nodes(side);
        stbrp_init_target(&ctx, side, side, nodes.data(), (int)nodes.size());
        const int ok = stbrp_pack_rects(&ctx, rects.data(), (int)rects.size());
        if (ok) break;
        side *= 2;
        if (side > maxSize) {
            err = "atlas exceeds max_size " + std::to_string(maxSize);
            return false;
        }
        for (auto& r : rects) r.was_packed = 0;
    }

    out.width  = side;
    out.height = side;
    out.pixels.assign(size_t(side) * side * 4, 0);   // alpha 0 background

    // Композ source pixels в atlas + placements. Спрайт кладётся со сдвигом
    // на extrude от угла своего rect'а - вокруг остаётся extrude-кайма для
    // bleed'а, а справа/снизу ещё padding-gutter.
    out.placements.reserve(images.size());
    for (const auto& r : rects) {
        const SourceImage& s = images[r.id];
        const int dstX = r.x + extrude;
        const int dstY = r.y + extrude;
        for (int y = 0; y < s.h; ++y) {
            std::memcpy(out.pixels.data() + ((dstY + y) * size_t(side) + dstX) * 4,
                        s.pixels.data() + (size_t(y) * s.w) * 4,
                        size_t(s.w) * 4);
        }

        // Edge-bleed: размножить краевые пиксели на extrude px наружу
        // (clamp-to-edge, включая углы). Читаем из уже скопированного
        // спрайта по зажатой координате. Все записи строго внутри rect'а:
        // [r.x, r.x + s.w + 2*extrude) ⊂ [r.x, r.x + r.w).
        for (int dy = -extrude; dy < s.h + extrude; ++dy) {
            for (int dx = -extrude; dx < s.w + extrude; ++dx) {
                if (dx >= 0 && dx < s.w && dy >= 0 && dy < s.h) continue; // интерьер уже скопирован
                const int cx = std::clamp(dx, 0, s.w - 1);
                const int cy = std::clamp(dy, 0, s.h - 1);
                std::memcpy(
                    out.pixels.data() + (size_t(dstY + dy) * side + (dstX + dx)) * 4,
                    out.pixels.data() + (size_t(dstY + cy) * side + (dstX + cx)) * 4,
                    4);
            }
        }

        out.placements.push_back({ dstX, dstY, s.w, s.h, s.name, s.pivotX, s.pivotY });
    }
    return true;
}

// --- Сериализация .ftex (F2DT) - minimal Raw RGBA8 без mipchain ----------

std::vector<uint8_t> SerializeTextureBlob(int w, int h, const std::vector<uint8_t>& pixels) {
    TextureHeader header{};
    std::memcpy(header.magic, kTextureBinaryMagic, 4);
    header.version  = kTextureBinaryVersion;
    header.flags    = 0;
    header.width    = (uint32_t)w;
    header.height   = (uint32_t)h;
    header.format   = TextureFormat::RGBA8;
    header.mipCount = 1;
    header.dataSize = (uint32_t)pixels.size();

    std::vector<uint8_t> blob(sizeof(header) + pixels.size());
    std::memcpy(blob.data(), &header, sizeof(header));
    std::memcpy(blob.data() + sizeof(header), pixels.data(), pixels.size());
    return blob;
}

// --- Сериализация .fsa (F2DA) -----------------------------------------------

std::vector<uint8_t> SerializeFsaBlob(int atlasW, int atlasH,
                                       const std::vector<PackedAtlas::Placement>& placements,
                                       const std::string& textureUri,
                                       int padding, bool insetUv) {
    // Half-texel inset чтобы избежать texel-bleeding между sprites при
    // Linear-фильтрации. Для pixel-art (Nearest + padding) выключается
    // директивой `inset false` - inset сжимает выборку 32px-арта до 31
    // texel'а, крайние ряды пикселей рисуются полуширины.
    const float invW = 1.0f / float(atlasW);
    const float invH = 1.0f / float(atlasH);
    const float insetU = insetUv ? 0.5f * invW : 0.0f;
    const float insetV = insetUv ? 0.5f * invH : 0.0f;

    // String pool: texturePath + все sprite names.
    std::vector<char> pool;
    auto intern = [&](const std::string& s) -> uint32_t {
        const uint32_t off = (uint32_t)pool.size();
        pool.insert(pool.end(), s.begin(), s.end());
        return off;
    };
    const uint32_t textureOff = intern(textureUri);
    const uint16_t textureLen = (uint16_t)textureUri.size();

    std::vector<FsaSpriteEntry> entries;
    entries.reserve(placements.size());
    for (const auto& p : placements) {
        FsaSpriteEntry e{};
        e.nameOffset = intern(p.name);
        e.nameLen    = (uint16_t)p.name.size();
        // UV в **top-down V** convention (engine-wide): uvY = top edge of
        // sprite cell (p.y из rect packer'а тоже top-down PNG coords).
        // SpriteBatch конвертирует в GL bottom-up через gl.v = 1 - top_down.v.
        e.uvX = float(p.x)       * invW + insetU;
        e.uvY = float(p.y)       * invH + insetV;
        e.uvW = float(p.w)       * invW - 2.0f * insetU;
        e.uvH = float(p.h)       * invH - 2.0f * insetV;
        e.pixelW = (uint32_t)p.w;
        e.pixelH = (uint32_t)p.h;
        e.pivotX = p.pivotX;
        e.pivotY = p.pivotY;
        entries.push_back(e);
    }
    (void)padding;

    const uint64_t entriesOff = sizeof(FsaHeader);
    const uint64_t entriesSize = entries.size() * sizeof(FsaSpriteEntry);
    const uint64_t poolOff    = entriesOff + entriesSize;
    const uint32_t poolSize   = (uint32_t)pool.size();
    const uint64_t total      = poolOff + poolSize;

    std::vector<uint8_t> blob(total, 0);

    FsaHeader header{};
    std::memcpy(header.magic, kFsaBinaryMagic, 4);
    header.version           = kFsaBinaryVersion;
    header.flags             = 0;
    header.spriteCount       = (uint32_t)entries.size();
    header.texturePathOffset = textureOff;
    header.texturePathLen    = textureLen;
    header.stringPoolOffset  = poolOff;
    header.stringPoolSize    = poolSize;
    std::memcpy(blob.data(), &header, sizeof(header));

    if (!entries.empty())
        std::memcpy(blob.data() + entriesOff, entries.data(), entriesSize);
    if (poolSize > 0)
        std::memcpy(blob.data() + poolOff, pool.data(), poolSize);
    return blob;
}

bool WriteFile(const fs::path& path, const void* data, std::size_t size) {
    const fs::path parent = path.parent_path();
    if (!parent.empty()) fs::create_directories(parent);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)size);
    return f.good();
}

} // namespace

int main(int argc, char** argv) {
    CliArgs args;
    if (!ParseCli(argc, argv, args)) return 1;

    // Read source text.
    std::ifstream f(args.input, std::ios::binary);
    if (!f) { std::cerr << "Cannot read " << args.input << "\n"; return 1; }
    std::stringstream ss; ss << f.rdbuf();
    const std::string src = ss.str();

    ParsedDecl decl;
    std::string err;
    bool parsed = false;
    try {
        parsed = ParseDecl(src, decl, err);
    } catch (const std::exception&) {
        err = "bad number";   // stoi/stof на не-числе
    }
    if (!parsed) {
        std::cerr << "Fire2DAtlasc: parse error in " << args.input.string() << ": " << err << "\n";
        return 1;
    }

    // Resolve sprite list: либо явный, либо из source_dir.
    std::vector<SourceImage> images;
    std::vector<fs::path>    deps;   // прочитанные файлы/папки - для depfile
    const fs::path baseDir = args.input.parent_path();

    // Резолв pivot для одного sprite'а по приоритету:
    //   1. inline (`sprite "n" "p" pivot X Y`) - для explicit
    //   2. named override (`pivot "n" X Y`)
    //   3. default_pivot
    auto resolvePivot = [&](const std::string& name,
                             float inlineX, float inlineY,
                             float& outX, float& outY)
    {
        if (!std::isnan(inlineX) && !std::isnan(inlineY)) {
            outX = inlineX; outY = inlineY; return;
        }
        auto it = decl.pivotOverrides.find(name);
        if (it != decl.pivotOverrides.end()) {
            outX = it->second.first; outY = it->second.second; return;
        }
        outX = decl.defaultPivotX; outY = decl.defaultPivotY;
    };
    auto fail = [&](const std::string& why) {
        std::cerr << "Fire2DAtlasc: " << args.input.filename().string() << ": " << why << "\n";
        return 1;
    };

    // --- Готовый атлас: image + прямоугольники / сетка ----------------------
    PackedAtlas atlas;
    bool        needsPacking = true;
    const bool  sheetMode    = !decl.imagePath.empty();
    if (!sheetMode && (!decl.rects.empty() || !decl.grids.empty()))
        return fail("'sprite ... rect' and 'grid' need an 'image \"sheet.png\"'");
    if (sheetMode && !decl.repack) {
        if (!decl.sprites.empty() || !decl.sourceDir.empty())
            return fail("'image' used as-is cannot be mixed with sprite files / source - "
                        "add 'repack true' to pack everything into one atlas");
        if (decl.extrude > 0)
            return fail("'extrude' needs re-packing: add 'repack true' "
                        "(an image used as-is has no gutter to bleed into)");
    }
    if (sheetMode) {
        SourceImage sheet;
        const fs::path sheetPath = baseDir / decl.imagePath;
        if (!LoadSourceImage(sheetPath, "", sheet, err)) return fail(err);
        deps.push_back(sheetPath);

        std::vector<PackedAtlas::Placement> slices;
        auto inSheet = [&](int x, int y, int w, int h) {
            return x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= sheet.w && y + h <= sheet.h;
        };
        for (const auto& r : decl.rects) {
            if (!inSheet(r.x, r.y, r.w, r.h))
                return fail("sprite \"" + r.name + "\" rect " + std::to_string(r.x) + " " +
                            std::to_string(r.y) + " " + std::to_string(r.w) + " " +
                            std::to_string(r.h) + " is outside the " + std::to_string(sheet.w) +
                            "x" + std::to_string(sheet.h) + " image");
            PackedAtlas::Placement p{ r.x, r.y, r.w, r.h, r.name, 0.5f, 0.5f };
            resolvePivot(r.name, r.pivotX, r.pivotY, p.pivotX, p.pivotY);
            slices.push_back(std::move(p));
        }
        auto isEmpty = [&](int x0, int y0, int w, int h) {
            for (int y = y0; y < y0 + h; ++y)
                for (int x = x0; x < x0 + w; ++x)
                    if (sheet.pixels[(size_t(y) * sheet.w + x) * 4 + 3] != 0) return false;
            return true;
        };
        for (const auto& g : decl.grids) {
            if (g.cellW <= 0 || g.cellH <= 0 || g.offsetX < 0 || g.offsetY < 0 ||
                g.spacingX < 0 || g.spacingY < 0)
                return fail("grid \"" + g.prefix + "\": cell size must be > 0, offset/spacing >= 0");
            const int availW = sheet.w - g.offsetX, availH = sheet.h - g.offsetY;
            const int cols = availW >= g.cellW ? (availW + g.spacingX) / (g.cellW + g.spacingX) : 0;
            const int rows = availH >= g.cellH ? (availH + g.spacingY) / (g.cellH + g.spacingY) : 0;
            if (cols * rows == 0)
                return fail("grid \"" + g.prefix + "\": no " + std::to_string(g.cellW) + "x" +
                            std::to_string(g.cellH) + " cell fits the image");
            const int total = g.count >= 0 ? std::min(g.count, cols * rows) : cols * rows;
            int kept = 0;
            for (int idx = 0; idx < total; ++idx) {
                const int x = g.offsetX + (idx % cols) * (g.cellW + g.spacingX);
                const int y = g.offsetY + (idx / cols) * (g.cellH + g.spacingY);
                if (!g.keepEmpty && isEmpty(x, y, g.cellW, g.cellH)) continue;
                const std::string name = g.prefix + "_" + std::to_string(idx);
                PackedAtlas::Placement p{ x, y, g.cellW, g.cellH, name, 0.5f, 0.5f };
                // Приоритет: pivot "name" > pivot сетки > default_pivot.
                if (decl.pivotOverrides.count(name) || std::isnan(g.pivotX))
                    resolvePivot(name, std::numeric_limits<float>::quiet_NaN(),
                                 std::numeric_limits<float>::quiet_NaN(), p.pivotX, p.pivotY);
                else { p.pivotX = g.pivotX; p.pivotY = g.pivotY; }
                slices.push_back(std::move(p));
                ++kept;
            }
            if (kept == 0)
                return fail("grid \"" + g.prefix + "\": all cells are empty (transparent)");
        }
        if (slices.empty()) return fail("'image' given but no 'sprite ... rect' / 'grid' defined");

        if (decl.repack) {
            // Нарезанные куски - как отдельные картинки: дальше обычная упаковка.
            for (const auto& s : slices) {
                SourceImage img;
                img.name = s.name; img.w = s.w; img.h = s.h;
                img.pivotX = s.pivotX; img.pivotY = s.pivotY;
                img.pixels.resize(size_t(s.w) * s.h * 4);
                for (int y = 0; y < s.h; ++y)
                    std::memcpy(img.pixels.data() + size_t(y) * s.w * 4,
                                sheet.pixels.data() + ((size_t(s.y + y) * sheet.w) + s.x) * 4,
                                size_t(s.w) * 4);
                images.push_back(std::move(img));
            }
        } else {
            // Картинка как есть: атлас = image, UV - по прямоугольникам.
            needsPacking = false;
            atlas.width      = sheet.w;
            atlas.height     = sheet.h;
            atlas.pixels     = std::move(sheet.pixels);
            atlas.placements = std::move(slices);
        }
    }

    if (!decl.sprites.empty()) {
        for (const auto& s : decl.sprites) {
            const fs::path p = baseDir / s.path;
            SourceImage img;
            if (!LoadSourceImage(p, s.name, img, err)) {
                std::cerr << "Fire2DAtlasc: " << err << "\n"; return 1;
            }
            deps.push_back(p);
            resolvePivot(s.name, s.pivotX, s.pivotY, img.pivotX, img.pivotY);
            images.push_back(std::move(img));
        }
    }
    if (!decl.sourceDir.empty()) {
        const fs::path dir = baseDir / decl.sourceDir;
        if (!fs::exists(dir) || !fs::is_directory(dir)) {
            std::cerr << "source dir doesn't exist: " << dir << "\n"; return 1;
        }
        // Папки - тоже зависимости: добавление/удаление кадра меняет mtime папки.
        deps.push_back(dir);
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            if (entry.is_directory()) { deps.push_back(entry.path()); continue; }
            if (!entry.is_regular_file()) continue;
            const auto ext = entry.path().extension().string();
            if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" &&
                ext != ".tga" && ext != ".bmp") continue;
            SourceImage img;
            const std::string nm = StemOf(entry.path());
            if (!LoadSourceImage(entry.path(), nm, img, err)) {
                std::cerr << "Fire2DAtlasc: " << err << "\n"; return 1;
            }
            deps.push_back(entry.path());
            // Source-scanned не имеет inline pivot → только override/default.
            resolvePivot(nm,
                std::numeric_limits<float>::quiet_NaN(),
                std::numeric_limits<float>::quiet_NaN(),
                img.pivotX, img.pivotY);
            images.push_back(std::move(img));
        }
    }
    if (needsPacking) {
        if (images.empty()) {
            std::cerr << "Fire2DAtlasc: no source sprites in " << args.input << "\n";
            return 1;
        }

        // Stable sort - diff-friendly between builds.
        std::sort(images.begin(), images.end(),
                  [](const SourceImage& a, const SourceImage& b) { return a.name < b.name; });

        if (!PackImages(std::move(images), decl.padding, decl.extrude,
                        decl.maxSize, atlas, err)) {
            std::cerr << "Fire2DAtlasc: pack failed: " << err << "\n"; return 1;
        }
    }

    // Имя спрайта - ключ (GetSprite): два спрайта с одним именем в атласе -
    // ошибка, а не молчаливое "последний победил".
    {
        std::unordered_map<std::string, int> seen;
        std::string dups;
        for (const auto& p : atlas.placements)
            if (++seen[p.name] == 2) dups += (dups.empty() ? "" : ", ") + ("\"" + p.name + "\"");
        if (!dups.empty()) return fail("duplicate sprite names: " + dups);
    }

    if (!args.depfile.empty()) {
        auto depPath = [](const fs::path& p) {
            std::error_code ec;
            const fs::path abs = fs::absolute(p, ec);
            std::string s = (ec ? p : abs).lexically_normal().generic_string(), r;
            for (char c : s) { if (c == ' ') r += '\\'; r += c; }
            return r;
        };
        std::sort(deps.begin(), deps.end());
        deps.erase(std::unique(deps.begin(), deps.end()), deps.end());
        if (args.depfile.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(args.depfile.parent_path(), ec);
        }
        std::ofstream d(args.depfile);
        d << depPath(args.outFsa) << ": \\\n  " << depPath(args.input);
        for (const auto& p : deps) d << " \\\n  " << depPath(p);
        d << "\n";
        if (!d) return fail("cannot write depfile " + args.depfile.string());
    }

    const auto texBlob = SerializeTextureBlob(atlas.width, atlas.height, atlas.pixels);
    const auto fsaBlob = SerializeFsaBlob(atlas.width, atlas.height,
                                            atlas.placements, args.textureUri,
                                            decl.padding, decl.insetUv);

    if (!WriteFile(args.outTexture, texBlob.data(), texBlob.size())) {
        std::cerr << "Cannot write " << args.outTexture << "\n"; return 1;
    }
    if (!WriteFile(args.outFsa, fsaBlob.data(), fsaBlob.size())) {
        std::cerr << "Cannot write " << args.outFsa << "\n"; return 1;
    }

    std::cout << "Fire2DAtlasc: " << atlas.placements.size() << " sprites"
              << " → atlas " << atlas.width << "x" << atlas.height
              << ", " << args.outTexture.filename()
              << " (" << texBlob.size() << " B) + "
              << args.outFsa.filename() << " (" << fsaBlob.size() << " B)\n";
    if (args.verbose) {
        for (const auto& p : atlas.placements) {
            std::cout << "  " << p.name << " " << p.w << "x" << p.h
                      << " @ (" << p.x << "," << p.y << ")\n";
        }
    }
    return 0;
}
