#pragma once

// Промежуточная модель: что источники (TTF / BMFont / листы / картинки /
// атласы спрайтов) достали до записи .fnt. Все картинки - RGBA8 top-down;
// одноканальные источники (TTF, SDF) кладут покрытие в alpha при rgb = 255.
// Метрики - пиксели при baseSize, y вниз (как stbtt): yoff - от базовой линии
// до верха картинки (< 0 - выше).

#include "FontAsset.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Fontc {

struct GlyphBitmap {
    uint32_t             codepoint = 0;
    int                  w = 0, h = 0;      // 0 - без пикселей (пробел)
    std::vector<uint8_t> rgba;              // w*h*4
    int                  page = 0;          // 0 - свой атлас, 1..N - FontBuild::atlases[page - 1]
    int                  srcX = 0, srcY = 0;   // где глиф лежит в картинке (листа / атласа)
    float                xoff = 0, yoff = 0;
    float                xadvance = 0;
    int                  aliasOf = -1;      // case_fallback: глиф-донор (свои пиксели не хранит)
};

struct KernPair {
    uint32_t first = 0, second = 0;
    float    amount = 0;
};

// Заимствованная страница: атлас спрайтов, собранный той же функцией, что и
// Fire2DAtlasc (Fire2DAtlasBuild).
struct BorrowedAtlas {
    std::string declPath;         // .spriteatlas (нормализованный) - ключ дедупликации
    std::string ref;              // путь от папки шрифта, без расширения
    int         w = 0, h = 0;
    bool        nearest = false;
    bool        filterSet = false;
};

struct FontBuild {
    std::vector<GlyphBitmap>   glyphs;
    std::vector<KernPair>      kerning;
    std::vector<BorrowedAtlas> atlases;
    float baseSize = 0, ascent = 0, descent = 0, lineGap = 0;
    bool  metricsFixed = false;   // метрики строки задал TTF / BMFont
    bool  sdf = false;
    bool  pixel = false;          // Nearest + привязка к пикселям в рантайме
    bool  colorSource = false;    // свои пиксели из листов / BMFont / картинок: R8 или RGBA решает writer
    int   sdfPadding = 0;

    std::vector<std::filesystem::path> deps;      // прочитанные файлы - для depfile
    std::vector<std::string>           notes;     // инфо (печатается с --verbose)
    std::vector<std::string>           warnings;  // печатается всегда
};

// Источники. assetDir - папка .font (относительные пути - от неё).
bool BakeTtf   (const FontAsset& a, const std::filesystem::path& assetDir, FontBuild& out, std::string& err);
bool BakeBmfont(const FontAsset& a, const std::filesystem::path& assetDir, FontBuild& out, std::string& err);
// Bitmap-шрифт целиком: TTF / BMFont, затем листы, атласы и картинки.
bool BakeBitmap(const FontAsset& a, const std::filesystem::path& assetDir, FontBuild& out, std::string& err);

// Картинка в памяти (RGBA8 top-down): лист, текстура атласа, отдельный файл.
struct SheetImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};
struct SheetMetrics {
    float ascent = 0, descent = 0, baseSize = 0;
    bool  set = false;
    bool  fixed = false;          // метрики задал TTF / BMFont - клетки их не трогают
    int   defaultSpace = 0;
};
// Глифы картинки по сеткам и прямоугольникам (s.glyphs с hasRect) на страницу page.
bool BakeSheetCells(const FontAsset& a, const Sheet& s, const SheetImage& im, const std::string& where,
                    int page, SheetMetrics& m, FontBuild& out, std::string& err);

// Общий хвост: поправки glyph/kern/line_height/case_fallback, выбор R8/RGBA,
// упаковка своего атласа, сериализация .fnt v3.
struct WriteResult {
    std::vector<uint8_t> blob;
    int  atlasW = 0, atlasH = 0;  // свой атлас (0 - нет)
    bool rgba = false;
    size_t glyphs = 0, kerning = 0;
};
bool BuildFnt(const FontAsset& a, FontBuild& b, WriteResult& out, std::string& err);

// Загрузка картинки (PNG/JPG/TGA/BMP) в RGBA8 top-down.
bool LoadImageRgba(const std::filesystem::path& p, int& w, int& h,
                   std::vector<uint8_t>& rgba, std::string& err);

} // namespace Fire2D::Fontc
