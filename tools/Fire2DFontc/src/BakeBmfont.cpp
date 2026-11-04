// BMFont (AngelCode) - текстовый .fnt, который пишут BMFont, Hiero, Littera,
// ShoeBox, Glyph Designer и т.п.:
//
//   info face="x" size=16 smooth=0 ...
//   common lineHeight=18 base=14 scaleW=256 scaleH=256 pages=1 alphaChnl=0 redChnl=4 ...
//   page id=0 file="x_0.png"
//   char id=65 x=0 y=0 width=7 height=9 xoffset=0 yoffset=5 xadvance=8 page=0 chnl=15
//   kerning first=65 second=86 amount=-1
//
// Координаты - пиксели страниц, (0,0) = верх-лево; yoffset - от верха строки,
// base - от верха строки до базовой линии. Несколько страниц сливаются в один
// атлас движка. XML и двоичный варианты - экспортируй как text.

#include "FontBuild.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace Fire2D::Fontc {

namespace {

// "key=value key2="quoted value"" → map. Первое слово - тег строки.
bool SplitLine(const std::string& line, std::string& tag, std::map<std::string, std::string>& kv) {
    size_t i = 0;
    auto skip = [&] { while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i; };
    skip();
    while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') tag.push_back(line[i++]);
    while (true) {
        skip();
        if (i >= line.size()) break;
        std::string key;
        while (i < line.size() && line[i] != '=' && line[i] != ' ' && line[i] != '\t') key.push_back(line[i++]);
        std::string val;
        if (i < line.size() && line[i] == '=') {
            ++i;
            if (i < line.size() && line[i] == '"') {
                ++i;
                while (i < line.size() && line[i] != '"') val.push_back(line[i++]);
                if (i < line.size()) ++i;
            } else {
                while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') val.push_back(line[i++]);
            }
        }
        kv[key] = val;
    }
    return !tag.empty();
}

int Num(const std::map<std::string, std::string>& kv, const char* key, int def = 0) {
    auto it = kv.find(key);
    if (it == kv.end() || it->second.empty()) return def;
    return std::atoi(it->second.c_str());
}

struct Page { int w = 0, h = 0; std::vector<uint8_t> rgba; };

} // namespace

bool BakeBmfont(const FontAsset& a, const fs::path& assetDir, FontBuild& out, std::string& err) {
    fs::path path(a.bmfontPath);
    if (path.is_relative()) path = assetDir / path;
    std::ifstream f(path, std::ios::binary);
    if (!f) { err = "cannot read BMFont '" + path.string() + "'"; return false; }
    std::stringstream ss; ss << f.rdbuf();
    const std::string text = ss.str();
    out.deps.push_back(path);
    if (text.rfind("BMF", 0) == 0) { err = "binary BMFont is not supported - export as text"; return false; }
    if (text.find("<?xml") != std::string::npos || text.find("<font>") != std::string::npos) {
        err = "XML BMFont is not supported - export as text (BMFont: Export Options -> Text)"; return false;
    }

    std::map<int, Page> pages;
    int lineHeight = 0, base = 0, smooth = 1, alphaChnl = 0, redChnl = 0;
    struct CharRec { int id, x, y, w, h, xo, yo, adv, page, chnl; };
    std::vector<CharRec> chars;
    std::vector<KernPair> kerns;

    std::istringstream lines(text);
    std::string line;
    int lineNo = 0;
    while (std::getline(lines, line)) {
        ++lineNo;
        std::string tag;
        std::map<std::string, std::string> kv;
        if (!SplitLine(line, tag, kv)) continue;
        if (tag == "info") {
            smooth = Num(kv, "smooth", 1);
        } else if (tag == "common") {
            lineHeight = Num(kv, "lineHeight");
            base       = Num(kv, "base");
            alphaChnl  = Num(kv, "alphaChnl", 0);
            redChnl    = Num(kv, "redChnl", 0);
            if (Num(kv, "packed", 0) != 0) { err = "packed BMFont (glyphs in separate channels) is not supported"; return false; }
        } else if (tag == "page") {
            const int id = Num(kv, "id");
            fs::path pp = path.parent_path() / fs::path(kv["file"]);
            Page pg;
            if (!LoadImageRgba(pp, pg.w, pg.h, pg.rgba, err)) return false;
            out.deps.push_back(pp);
            // Глиф в RGB, alpha пустая/единичная (alphaChnl 3 = 0, 4 = 1) -
            // берём покрытие из красного канала.
            if ((alphaChnl == 3 || alphaChnl == 4) && (redChnl == 0 || redChnl == 2)) {
                for (size_t i = 0; i < pg.rgba.size(); i += 4) {
                    pg.rgba[i + 3] = pg.rgba[i];
                    pg.rgba[i] = pg.rgba[i + 1] = pg.rgba[i + 2] = 255;
                }
            }
            pages[id] = std::move(pg);
        } else if (tag == "char") {
            chars.push_back({ Num(kv, "id"), Num(kv, "x"), Num(kv, "y"), Num(kv, "width"), Num(kv, "height"),
                              Num(kv, "xoffset"), Num(kv, "yoffset"), Num(kv, "xadvance"),
                              Num(kv, "page"), Num(kv, "chnl", 15) });
        } else if (tag == "kerning") {
            kerns.push_back({ uint32_t(Num(kv, "first")), uint32_t(Num(kv, "second")),
                              float(Num(kv, "amount")) });
        }
    }
    if (lineHeight <= 0 || chars.empty()) { err = "'" + path.string() + "' has no 'common lineHeight' or no chars"; return false; }

    std::unordered_set<uint32_t> seen;
    for (const CharRec& c : chars) {
        if (c.id < 0) continue;   // id=-1 - "неизвестный символ" некоторых экспортёров
        if (c.chnl != 15 && c.chnl != 0) { err = "char " + std::to_string(c.id) + ": per-channel glyphs (chnl) are not supported"; return false; }
        if (!seen.insert(uint32_t(c.id)).second) continue;
        GlyphBitmap g;
        g.codepoint = uint32_t(c.id);
        g.xadvance  = float(c.adv);
        if (c.w > 0 && c.h > 0) {
            auto it = pages.find(c.page);
            if (it == pages.end()) { err = "char " + std::to_string(c.id) + " refers to missing page " + std::to_string(c.page); return false; }
            const Page& pg = it->second;
            if (c.x < 0 || c.y < 0 || c.x + c.w > pg.w || c.y + c.h > pg.h) {
                err = "char " + std::to_string(c.id) + " is outside its page image"; return false;
            }
            g.w = c.w; g.h = c.h;
            g.rgba.resize(size_t(c.w) * c.h * 4);
            for (int y = 0; y < c.h; ++y)
                std::copy_n(&pg.rgba[(size_t(c.y + y) * pg.w + c.x) * 4], size_t(c.w) * 4,
                            &g.rgba[size_t(y) * c.w * 4]);
            g.xoff = float(c.xo);
            g.yoff = float(c.yo - base);
        }
        out.glyphs.push_back(std::move(g));
    }
    for (const KernPair& k : kerns)
        if (seen.count(k.first) && seen.count(k.second) && k.amount != 0.0f) out.kerning.push_back(k);

    out.colorSource = true;
    out.pixel    = a.filter == Filter::Nearest || (a.filter == Filter::Default && smooth == 0);
    out.ascent   = float(base);
    out.descent  = -float(lineHeight - base);
    out.baseSize = float(lineHeight);
    out.lineGap  = 0.0f;
    return true;
}

} // namespace Fire2D::Fontc
