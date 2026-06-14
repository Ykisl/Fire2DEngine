// Fire2DFontc - offline шрифтовый компилятор с SDF-выпеканием.
//
// Использование:
//   Fire2DFontc --asset path/to/SegoeUI.font --output path/to/SegoeUI.fnt
//
// Формат .font (см. Demos/UiDemo/assets/SegoeUI.font для примера):
//
//   font "OutputName" {
//       source     "relative/or/absolute/path/to.ttf"
//       pixel_size 64
//       atlas      2048
//       padding    6        // SDF spread в пикселях (default 6)
//
//       glyphs {
//           range 32 126            // ASCII
//           range 0x00A0 0x00FF     // Latin-1 supplement
//           range 0x0400 0x04FF     // Cyrillic
//           chars "→←АБВ"           // явные дополнительные глифы (UTF-8)
//       }
//   }
//
// Атлас всегда печётся как SDF через stbtt_GetCodepointSDF + stb_rect_pack:
//   • R8 хранит signed distance (0..255, 128 = кромка глифа)
//   • runtime раскладывает в RGBA8 (1,1,1,distance) - Text.shader умножает
//     цвет на smoothstep(0.5±fwidth(d), d) → чёткий край при любом размере.
//
// Формат .fnt v2 описан в Fire2D/Graphics/FontBinary.h.

// Включаем rect-pack ПЕРВЫМ - stb_truetype при наличии STBRP_VERSION
// использует внешний rect_pack вместо встроенной упрощённой версии.
#define STB_RECT_PACK_IMPLEMENTATION
#include <stb_rect_pack.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include "Fire2D/Graphics/Text/FontBinary.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

using Fire2D::Graphics::FontBinaryHeader;
using Fire2D::Graphics::FontBinaryGlyph;
using Fire2D::Graphics::kFontBinaryMagic;
using Fire2D::Graphics::kFontBinaryVersion;
using Fire2D::Graphics::kFontFlag_SDF;

namespace {

struct Range {
    int firstCodepoint;
    int numChars;
};

struct Asset {
    std::string outputName;
    std::string sourcePath;
    float       pixelSize = 64.0f;
    int         atlasSize = 2048;
    int         padding   = 6;     // SDF spread в pixel'ах
    std::vector<Range>    ranges;
    std::vector<uint32_t> explicitCodepoints;
};

// ============================================================================
// Lexer + parser .font
// ============================================================================

struct Token {
    enum K { Word, Number, String, LBrace, RBrace, End };
    K           kind;
    std::string text;
    long long   value = 0;
};

class Lex {
public:
    explicit Lex(std::string s) : m_Src(std::move(s)) {}

    Token Next() {
        for (;;) {
            while (m_Pos < m_Src.size() && std::isspace((unsigned char)m_Src[m_Pos])) ++m_Pos;
            if (m_Pos + 1 < m_Src.size() && m_Src[m_Pos] == '/' && m_Src[m_Pos+1] == '/') {
                while (m_Pos < m_Src.size() && m_Src[m_Pos] != '\n') ++m_Pos;
                continue;
            }
            break;
        }
        if (m_Pos >= m_Src.size()) return { Token::End, "", 0 };
        const char c = m_Src[m_Pos];

        if (c == '{') { ++m_Pos; return { Token::LBrace, "{", 0 }; }
        if (c == '}') { ++m_Pos; return { Token::RBrace, "}", 0 }; }

        if (c == '"') {
            ++m_Pos;
            std::string out;
            while (m_Pos < m_Src.size() && m_Src[m_Pos] != '"') {
                if (m_Src[m_Pos] == '\\' && m_Pos + 1 < m_Src.size()) {
                    const char e = m_Src[m_Pos + 1];
                    char r = e;
                    if      (e == 'n')  r = '\n';
                    else if (e == 't')  r = '\t';
                    else if (e == 'r')  r = '\r';
                    else if (e == '\\') r = '\\';
                    else if (e == '"')  r = '"';
                    out.push_back(r);
                    m_Pos += 2;
                } else {
                    out.push_back(m_Src[m_Pos++]);
                }
            }
            if (m_Pos < m_Src.size()) ++m_Pos;
            return { Token::String, std::move(out), 0 };
        }

        if (std::isdigit((unsigned char)c) ||
            (c == '-' && m_Pos+1 < m_Src.size() && std::isdigit((unsigned char)m_Src[m_Pos+1])))
        {
            std::string s;
            if (c == '-') { s.push_back('-'); ++m_Pos; }
            if (m_Pos+1 < m_Src.size() && m_Src[m_Pos] == '0' &&
                (m_Src[m_Pos+1] == 'x' || m_Src[m_Pos+1] == 'X'))
            {
                s.append("0x"); m_Pos += 2;
                while (m_Pos < m_Src.size() && std::isxdigit((unsigned char)m_Src[m_Pos]))
                    s.push_back(m_Src[m_Pos++]);
            } else {
                while (m_Pos < m_Src.size() && std::isdigit((unsigned char)m_Src[m_Pos]))
                    s.push_back(m_Src[m_Pos++]);
            }
            const long long v = std::strtoll(s.c_str(), nullptr, 0);
            return { Token::Number, std::move(s), v };
        }

        if (std::isalpha((unsigned char)c) || c == '_') {
            std::string s;
            while (m_Pos < m_Src.size() &&
                   (std::isalnum((unsigned char)m_Src[m_Pos]) || m_Src[m_Pos] == '_'))
                s.push_back(m_Src[m_Pos++]);
            return { Token::Word, std::move(s), 0 };
        }

        ++m_Pos;
        return Next();
    }

private:
    std::string m_Src;
    size_t      m_Pos = 0;
};

void DecodeUtf8(const std::string& s, std::vector<uint32_t>& out) {
    for (size_t i = 0; i < s.size(); ) {
        const uint8_t b0 = (uint8_t)s[i];
        if (b0 < 0x80) { out.push_back(b0); ++i; continue; }
        auto tail = [&](size_t n, uint32_t base) -> uint32_t {
            if (i + n >= s.size()) { i = s.size(); return '?'; }
            uint32_t cp = base;
            for (size_t k = 1; k <= n; ++k) {
                const uint8_t bk = (uint8_t)s[i + k];
                if ((bk & 0xC0) != 0x80) { i += k; return '?'; }
                cp = (cp << 6) | (bk & 0x3F);
            }
            i += n + 1;
            return cp;
        };
        if ((b0 & 0xE0) == 0xC0)      out.push_back(tail(1, b0 & 0x1F));
        else if ((b0 & 0xF0) == 0xE0) out.push_back(tail(2, b0 & 0x0F));
        else if ((b0 & 0xF8) == 0xF0) out.push_back(tail(3, b0 & 0x07));
        else                          { out.push_back('?'); ++i; }
    }
}

bool ParseFontAsset(const std::string& text, Asset& a, std::string& err) {
    Lex lex(text);
    auto expect = [&](Token::K k, const char* what) -> bool {
        Token t = lex.Next();
        if (t.kind != k) { err = std::string("expected ") + what + ", got '" + t.text + "'"; return false; }
        return true;
    };

    {
        Token t = lex.Next();
        if (t.kind != Token::Word || t.text != "font") { err = "expected `font` keyword"; return false; }
    }
    {
        Token t = lex.Next();
        if (t.kind != Token::String) { err = "expected font name as string after `font`"; return false; }
        a.outputName = t.text;
    }
    if (!expect(Token::LBrace, "`{`")) return false;

    for (;;) {
        Token t = lex.Next();
        if (t.kind == Token::RBrace) return true;
        if (t.kind != Token::Word) { err = "expected directive name"; return false; }
        const std::string name = t.text;

        if (name == "source") {
            Token v = lex.Next();
            if (v.kind != Token::String) { err = "source: expected string"; return false; }
            a.sourcePath = v.text;
        } else if (name == "pixel_size" || name == "pixelSize") {
            Token v = lex.Next();
            if (v.kind != Token::Number) { err = "pixel_size: expected number"; return false; }
            a.pixelSize = (float)v.value;
        } else if (name == "atlas") {
            Token v = lex.Next();
            if (v.kind != Token::Number) { err = "atlas: expected number"; return false; }
            a.atlasSize = (int)v.value;
        } else if (name == "padding") {
            Token v = lex.Next();
            if (v.kind != Token::Number) { err = "padding: expected number"; return false; }
            a.padding = (int)v.value;
        } else if (name == "glyphs") {
            if (!expect(Token::LBrace, "`{` after `glyphs`")) return false;
            for (;;) {
                Token g = lex.Next();
                if (g.kind == Token::RBrace) break;
                if (g.kind != Token::Word) { err = "glyphs: expected directive"; return false; }
                if (g.text == "range") {
                    Token a1 = lex.Next();
                    Token a2 = lex.Next();
                    if (a1.kind != Token::Number || a2.kind != Token::Number) {
                        err = "range: expected two numbers"; return false;
                    }
                    if (a2.value < a1.value) { err = "range: end < start"; return false; }
                    Range r{ (int)a1.value, (int)(a2.value - a1.value + 1) };
                    a.ranges.push_back(r);
                } else if (g.text == "chars") {
                    Token v = lex.Next();
                    if (v.kind != Token::String) { err = "chars: expected string"; return false; }
                    DecodeUtf8(v.text, a.explicitCodepoints);
                } else {
                    err = "glyphs: unknown directive `" + g.text + "`"; return false;
                }
            }
        } else {
            err = "unknown directive `" + name + "`"; return false;
        }
    }
}

// ============================================================================
// File helpers
// ============================================================================

std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return {};
    const std::streamsize size = f.tellg();
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf((size_t)size);
    if (!f.read((char*)buf.data(), size)) return {};
    return buf;
}

std::string ReadTextFile(const std::string& path) {
    auto bytes = ReadFile(path);
    return std::string((const char*)bytes.data(), bytes.size());
}

bool WriteFile(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data.data(), (std::streamsize)data.size());
    return f.good();
}

void PrintHelp() {
    std::fprintf(stderr,
        "Fire2DFontc - bake .font asset into SDF .fnt atlas\n"
        "\n"
        "Usage:\n"
        "  Fire2DFontc --asset path/to/file.font --output path/to/output.fnt\n");
}

// ============================================================================
// SDF baking core
// ============================================================================

// Один глиф, выпеченный stbtt_GetCodepointSDF.
struct BakedGlyph {
    uint32_t codepoint;
    int      sdfW, sdfH;       // размер SDF-бitmapа (включая padding)
    int      xoff, yoff;       // смещение SDF top-left относительно pen position
    float    xadvance;         // pen advance в pixel'ах при baseSize
    std::vector<uint8_t> bits; // SDF pixels, row-major (Y-down)
};

bool BakeAllGlyphs(const stbtt_fontinfo& fi, float scale,
                   const Asset& asset,
                   std::vector<BakedGlyph>& out)
{
    out.clear();

    const int    padding         = asset.padding;
    const unsigned char onedge   = 128;
    const float  pixel_dist_scale = (float)onedge / (float)padding;

    auto bake = [&](uint32_t codepoint) {
        int w, h, xoff, yoff;
        unsigned char* sdf = stbtt_GetCodepointSDF(
            &fi, scale, (int)codepoint,
            padding, onedge, pixel_dist_scale,
            &w, &h, &xoff, &yoff);

        // Метрики advance - независимо от SDF (стандартные HMetrics).
        int advance_unscaled, lsb;
        stbtt_GetCodepointHMetrics(&fi, (int)codepoint, &advance_unscaled, &lsb);
        const float xadvance = advance_unscaled * scale;

        BakedGlyph g;
        g.codepoint = codepoint;
        g.sdfW = w;
        g.sdfH = h;
        g.xoff = xoff;
        g.yoff = yoff;
        g.xadvance = xadvance;
        if (sdf && w > 0 && h > 0) {
            g.bits.assign(sdf, sdf + (size_t)w * h);
        }
        if (sdf) stbtt_FreeSDF(sdf, nullptr);
        out.push_back(std::move(g));
    };

    for (const auto& r : asset.ranges) {
        for (int i = 0; i < r.numChars; ++i) bake((uint32_t)(r.firstCodepoint + i));
    }
    for (uint32_t cp : asset.explicitCodepoints) bake(cp);
    return true;
}

// Пакуем bakedGlyphs в атлас через stb_rect_pack. Возвращает координаты в
// атласе для каждого глифа (x, y), либо (-1, -1) если не вписался.
struct Placed { int x; int y; bool placed; };

std::vector<Placed> PackAtlas(const std::vector<BakedGlyph>& glyphs, int atlasSize) {
    std::vector<stbrp_rect> rects;
    rects.reserve(glyphs.size());
    for (size_t i = 0; i < glyphs.size(); ++i) {
        stbrp_rect r{};
        r.id = (int)i;
        // 1 pixel spacer между глифами на всякий случай.
        r.w = glyphs[i].sdfW > 0 ? (stbrp_coord)(glyphs[i].sdfW + 1) : 0;
        r.h = glyphs[i].sdfH > 0 ? (stbrp_coord)(glyphs[i].sdfH + 1) : 0;
        rects.push_back(r);
    }

    std::vector<stbrp_node> nodes(atlasSize);
    stbrp_context ctx;
    stbrp_init_target(&ctx, atlasSize, atlasSize, nodes.data(), (int)nodes.size());
    stbrp_pack_rects(&ctx, rects.data(), (int)rects.size());

    std::vector<Placed> out(glyphs.size());
    for (size_t i = 0; i < rects.size(); ++i) {
        out[(size_t)rects[i].id] = { rects[i].x, rects[i].y, rects[i].was_packed != 0 };
    }
    return out;
}

void BlitGlyphsIntoAtlas(const std::vector<BakedGlyph>& glyphs,
                         const std::vector<Placed>& placement,
                         std::vector<uint8_t>& atlas, int atlasSize)
{
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const auto& g = glyphs[i];
        const auto& p = placement[i];
        if (!p.placed || g.bits.empty()) continue;
        for (int y = 0; y < g.sdfH; ++y) {
            const uint8_t* src = &g.bits[(size_t)y * g.sdfW];
            uint8_t* dst = &atlas[(size_t)(p.y + y) * atlasSize + p.x];
            std::memcpy(dst, src, (size_t)g.sdfW);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string assetPath;
    std::string outputPath;

    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", what); std::exit(1); }
            return argv[++i];
        };
        if      (a == "--asset"  || a == "-a") assetPath  = next("--asset");
        else if (a == "--output" || a == "-o") outputPath = next("--output");
        else if (a == "--help"   || a == "-h") { PrintHelp(); return 0; }
        else { std::fprintf(stderr, "unknown argument: %s\n", argv[i]); PrintHelp(); return 1; }
    }

    if (assetPath.empty() || outputPath.empty()) { PrintHelp(); return 1; }

    const std::string assetText = ReadTextFile(assetPath);
    if (assetText.empty()) {
        std::fprintf(stderr, "cannot read asset '%s'\n", assetPath.c_str());
        return 1;
    }
    Asset asset;
    std::string err;
    if (!ParseFontAsset(assetText, asset, err)) {
        std::fprintf(stderr, "parse error in '%s': %s\n", assetPath.c_str(), err.c_str());
        return 1;
    }
    if (asset.sourcePath.empty()) {
        std::fprintf(stderr, "asset '%s': missing `source` directive\n", assetPath.c_str());
        return 1;
    }
    if (asset.ranges.empty() && asset.explicitCodepoints.empty()) {
        std::fprintf(stderr, "asset '%s': empty `glyphs { ... }`\n", assetPath.c_str());
        return 1;
    }

    namespace fs = std::filesystem;
    fs::path resolvedSrc(asset.sourcePath);
    if (resolvedSrc.is_relative()) {
        resolvedSrc = fs::path(assetPath).parent_path() / resolvedSrc;
    }

    auto ttf = ReadFile(resolvedSrc.string());
    if (ttf.empty()) {
        std::fprintf(stderr, "cannot read TTF '%s'\n", resolvedSrc.string().c_str());
        return 1;
    }

    stbtt_fontinfo fi;
    if (!stbtt_InitFont(&fi, ttf.data(), 0)) {
        std::fprintf(stderr, "stbtt_InitFont failed\n");
        return 1;
    }
    const float scale = stbtt_ScaleForPixelHeight(&fi, asset.pixelSize);
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&fi, &ascent, &descent, &lineGap);

    // 1) Бакаем все глифы как SDF-битмапы.
    std::vector<BakedGlyph> baked;
    BakeAllGlyphs(fi, scale, asset, baked);

    // 2) Пакуем в атлас.
    auto placement = PackAtlas(baked, asset.atlasSize);
    int placedCount = 0;
    for (auto& p : placement) if (p.placed) ++placedCount;
    if (placedCount < (int)baked.size()) {
        std::fprintf(stderr,
            "warning: %d/%zu glyphs не влезли в атлас (увеличь atlas или уменьши pixel_size/padding)\n",
            (int)baked.size() - placedCount, baked.size());
    }

    // 3) Атлас как линейный R8 buffer.
    std::vector<uint8_t> atlas((size_t)asset.atlasSize * asset.atlasSize, 0);
    BlitGlyphsIntoAtlas(baked, placement, atlas, asset.atlasSize);

    // 4) Строим glyph table - UV в normalized GL Y-up конвенции, метрики
    //    в SDF-расширенных координатах (включая padding по краям).
    const float invW = 1.0f / (float)asset.atlasSize;
    const float invH = 1.0f / (float)asset.atlasSize;

    std::vector<FontBinaryGlyph> glyphs;
    glyphs.reserve(baked.size());
    for (size_t i = 0; i < baked.size(); ++i) {
        const auto& g = baked[i];
        const auto& p = placement[i];

        FontBinaryGlyph fg{};
        fg.codepoint = g.codepoint;
        fg.xadvance  = g.xadvance;

        // Глифы без пикселей (пробел, NBSP, прочие whitespace) попадают в
        // table тоже - runtime использует только xadvance, quad не рисует
        // (w/h остаются нулевыми).
        if (p.placed && g.sdfW > 0 && g.sdfH > 0) {
            fg.u0 = p.x          * invW;
            fg.u1 = (p.x+g.sdfW) * invW;
            // UV в top-down V convention: v0 = top edge of glyph (p.y из
            // rect packer'а - PNG row from top). SpriteBatch/SDFTextBatch
            // сами переводят в GL bottom-up.
            fg.v0 = (float)(p.y)          * invH;
            fg.v1 = (float)(p.y + g.sdfH) * invH;
            fg.w  = (float)g.sdfW;
            fg.h  = (float)g.sdfH;
            fg.xoff = (float)g.xoff;
            fg.yoff = (float)g.yoff;
        }

        glyphs.push_back(fg);
    }

    // 5) Header
    FontBinaryHeader header{};
    std::memcpy(header.magic, kFontBinaryMagic, 8);
    header.version     = kFontBinaryVersion;
    header.atlasWidth  = (uint32_t)asset.atlasSize;
    header.atlasHeight = (uint32_t)asset.atlasSize;
    header.pixelSize   = asset.pixelSize;
    header.ascent      = ascent  * scale;
    header.descent     = descent * scale;
    header.lineGap     = lineGap * scale;
    header.glyphCount  = (uint32_t)glyphs.size();
    header.flags       = kFontFlag_SDF;
    header.sdfPadding  = asset.padding;

    std::vector<uint8_t> blob;
    blob.reserve(sizeof(header) + glyphs.size() * sizeof(FontBinaryGlyph) + atlas.size());
    blob.insert(blob.end(), (const uint8_t*)&header,
                            (const uint8_t*)&header + sizeof(header));
    blob.insert(blob.end(), (const uint8_t*)glyphs.data(),
                            (const uint8_t*)glyphs.data() + glyphs.size() * sizeof(FontBinaryGlyph));
    blob.insert(blob.end(), atlas.begin(), atlas.end());

    if (!WriteFile(outputPath, blob)) {
        std::fprintf(stderr, "cannot write '%s'\n", outputPath.c_str());
        return 1;
    }

    std::fprintf(stderr,
        "Fire2DFontc[SDF]: %s → %s | font=\"%s\" %d glyphs (%d packed), atlas %dx%d, "
        "baseSize %.1f, padding %d, %zu bytes\n",
        assetPath.c_str(), outputPath.c_str(), asset.outputName.c_str(),
        (int)baked.size(), placedCount, asset.atlasSize, asset.atlasSize,
        asset.pixelSize, asset.padding, blob.size());
    return 0;
}
