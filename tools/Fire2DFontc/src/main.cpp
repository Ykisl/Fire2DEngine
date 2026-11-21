// Fire2DFontc - offline компилятор шрифтов: .font → .fnt (v3).
//
//   Fire2DFontc --asset path/to/X.font --output path/to/X.fnt
//               [--depfile <path>] [--verbose]
//
// Первая строка .font - тип шрифта:
//
//   font "UI" {                          // SDF из TTF/OTF: любой размер и поворот
//       type       sdf
//       source     "fonts/Inter.ttf"
//       pixel_size 48
//       glyphs { range 32 126  range 0x0400 0x045F  chars "→★" }
//   }
//
//   font "Pixel" {                       // растр со своим атласом: лист глифов,
//       type bitmap                      // TTF (source) или BMFont (bmfont "x.fnt")
//       sheet "pixel_font.png" {
//           grid  6 8
//           chars " !\"#$%&'()*+,-./0123456789:;<=>?"
//           chars "@ABCDEFGHIJKLMNOPQRSTUVWXYZ"
//       }
//       baseline       7                 // строка базовой линии от верха клетки
//       case_fallback  true              // строчных нет - рисуем прописными
//   }
//
//   font "Hud" {                         // гибрид: глифы атласа спрайтов (без копии)
//       type bitmap                      // + отдельные картинки (в свой атлас)
//       atlas "HudSprites.spriteatlas" {
//           grid  6 8  chars "0123456789"
//           glyph "●" sprite "coin"
//       }
//       glyph "★" image "star.png"
//   }
//
// Полный синтаксис - CLAUDE.md, секция "Шрифты". Формат .fnt -
// Fire2D/IO/Font/FontSerialization.h (данные - IO::FontData).

#include "FontAsset.h"
#include "FontBuild.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using namespace Fire2D::Fontc;

namespace {

void PrintHelp() {
    std::fprintf(stderr,
        "Fire2DFontc - bake a .font asset (type sdf | bitmap) into .fnt\n\n"
        "Usage:\n"
        "  Fire2DFontc --asset <file.font> --output <file.fnt> [--depfile <path>] [--verbose]\n");
}

std::string DepPath(const fs::path& p) {
    std::error_code ec;
    const fs::path abs = fs::absolute(p, ec);
    std::string s = (ec ? p : abs).lexically_normal().generic_string(), r;
    for (char c : s) { if (c == ' ') r += '\\'; r += c; }
    return r;
}

} // namespace

int main(int argc, char** argv) {
    fs::path assetPath, outputPath, depfile;
    bool verbose = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "Fire2DFontc: %s needs a value\n", argv[i]); std::exit(2); }
            return argv[++i];
        };
        if      (a == "--asset"  || a == "-a") assetPath  = next();
        else if (a == "--output" || a == "-o") outputPath = next();
        else if (a == "--depfile")             depfile    = next();
        else if (a == "--verbose" || a == "-v") verbose   = true;
        else if (a == "--help"   || a == "-h") { PrintHelp(); return 0; }
        else { std::fprintf(stderr, "Fire2DFontc: unknown argument '%s'\n", argv[i]); PrintHelp(); return 2; }
    }
    if (assetPath.empty() || outputPath.empty()) { PrintHelp(); return 2; }

    std::ifstream in(assetPath, std::ios::binary);
    if (!in) { std::fprintf(stderr, "Fire2DFontc: cannot read '%s'\n", assetPath.string().c_str()); return 1; }
    std::stringstream ss; ss << in.rdbuf();

    const std::string file = assetPath.filename().string();
    FontAsset asset;
    std::string err;
    if (!ParseFontAsset(ss.str(), asset, err)) {
        std::fprintf(stderr, "Fire2DFontc: %s: %s\n", file.c_str(), err.c_str());
        return 1;
    }

    const fs::path dir = assetPath.parent_path();
    FontBuild build;
    bool ok = false;
    if (asset.type == FontType::Sdf) ok = BakeTtf   (asset, dir, build, err);
    else                             ok = BakeBitmap(asset, dir, build, err);
    WriteResult res;
    if (ok) ok = BuildFnt(asset, build, res, err);
    if (!ok) { std::fprintf(stderr, "Fire2DFontc: %s: %s\n", file.c_str(), err.c_str()); return 1; }

    std::error_code ec;
    if (outputPath.has_parent_path()) fs::create_directories(outputPath.parent_path(), ec);
    {
        std::ofstream o(outputPath, std::ios::binary | std::ios::trunc);
        if (!o || !o.write(reinterpret_cast<const char*>(res.blob.data()), std::streamsize(res.blob.size()))) {
            std::fprintf(stderr, "Fire2DFontc: cannot write '%s'\n", outputPath.string().c_str());
            return 1;
        }
    }
    if (!depfile.empty()) {
        if (depfile.has_parent_path()) fs::create_directories(depfile.parent_path(), ec);
        std::ofstream d(depfile);
        d << DepPath(outputPath) << ": \\\n  " << DepPath(assetPath);
        for (const auto& p : build.deps) d << " \\\n  " << DepPath(p);
        d << "\n";
        if (!d) { std::fprintf(stderr, "Fire2DFontc: cannot write depfile '%s'\n", depfile.string().c_str()); return 1; }
    }

    for (const auto& w : build.warnings)
        std::fprintf(stderr, "Fire2DFontc: %s: warning: %s\n", file.c_str(), w.c_str());
    if (verbose)
        for (const auto& n : build.notes)
            std::fprintf(stderr, "Fire2DFontc: %s: note: %s\n", file.c_str(), n.c_str());
    std::string pages;
    if (res.atlasW > 0)
        pages = "own atlas " + std::to_string(res.atlasW) + "x" + std::to_string(res.atlasH) + (res.rgba ? " RGBA" : " R8");
    for (const auto& at : build.atlases)
        pages += (pages.empty() ? "" : " + ") + ("atlas " + at.ref + " " + std::to_string(at.w) + "x" +
                                                 std::to_string(at.h) + " (shared)");
    std::printf("Fire2DFontc[%s: %s]: %s -> %s | %zu glyphs, %zu kerning pairs, %s%s, base %.0f px, %zu bytes\n",
                FontKindName(asset), FontSourcesText(asset).c_str(), file.c_str(),
                outputPath.filename().string().c_str(), res.glyphs, res.kerning, pages.c_str(),
                build.pixel ? ", pixel" : "", build.baseSize, res.blob.size());
    return 0;
}
