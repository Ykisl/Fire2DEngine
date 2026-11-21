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
//       filter nearest   // фильтр текстуры атласа, запекается в .ftex
//                        // (nearest | linear; без него решает загрузчик)
//   }
//
// Сборка (разбор, нарезка, упаковка) - AtlasBuild.{h,cpp}: её же использует
// Fire2DFontc для глифов шрифта из атласа (atlas { } в .font).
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

#include "AtlasBuild.h"

#include "Fire2D/IO/Sprite/SpriteAtlasSerialization.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::Atlasc;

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

    AtlasResult atlas;
    std::string err;
    if (!BuildAtlas(args.input, atlas, err)) {
        std::cerr << "Fire2DAtlasc: " << args.input.filename().string() << ": " << err << "\n";
        return 1;
    }

    if (!args.depfile.empty()) {
        auto depPath = [](const fs::path& p) {
            std::error_code ec;
            const fs::path abs = fs::absolute(p, ec);
            std::string s = (ec ? p : abs).lexically_normal().generic_string(), r;
            for (char c : s) { if (c == ' ') r += '\\'; r += c; }
            return r;
        };
        std::vector<fs::path> deps = atlas.deps;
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
        if (!d) {
            std::cerr << "Fire2DAtlasc: cannot write depfile " << args.depfile.string() << "\n";
            return 1;
        }
    }

    const auto  texBlob = SerializeTextureBlob(atlas);
    std::string why;
    const auto  fsaBlob = Fire2D::IO::WriteSpriteAtlasData(MakeSpriteAtlasData(atlas, args.textureUri), &why);
    if (fsaBlob.empty()) {
        std::cerr << "Fire2DAtlasc: " << args.input.filename().string() << ": " << why << "\n";
        return 1;
    }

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
