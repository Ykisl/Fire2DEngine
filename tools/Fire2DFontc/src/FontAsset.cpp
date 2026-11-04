#include "FontAsset.h"

#include <cctype>
#include <cstdlib>

namespace Fire2D::Fontc {

namespace {

struct Token {
    enum K { Word, Number, String, LBrace, RBrace, End };
    K           kind  = End;
    std::string text;
    long long   value = 0;
    int         line  = 1;
};

class Lex {
public:
    explicit Lex(const std::string& s) : m_Src(s) {}

    Token Next() {
        if (m_HasPeek) { m_HasPeek = false; return m_Peek; }
        return Scan();
    }
    const Token& Peek() {
        if (!m_HasPeek) { m_Peek = Scan(); m_HasPeek = true; }
        return m_Peek;
    }

private:
    Token Scan() {
        for (;;) {
            while (m_Pos < m_Src.size() && std::isspace((unsigned char)m_Src[m_Pos])) {
                if (m_Src[m_Pos] == '\n') ++m_Line;
                ++m_Pos;
            }
            if (m_Pos + 1 < m_Src.size() && m_Src[m_Pos] == '/' && m_Src[m_Pos + 1] == '/') {
                while (m_Pos < m_Src.size() && m_Src[m_Pos] != '\n') ++m_Pos;
                continue;
            }
            break;
        }
        Token t; t.line = m_Line;
        if (m_Pos >= m_Src.size()) { t.kind = Token::End; return t; }
        const char c = m_Src[m_Pos];
        if (c == '{') { ++m_Pos; t.kind = Token::LBrace; t.text = "{"; return t; }
        if (c == '}') { ++m_Pos; t.kind = Token::RBrace; t.text = "}"; return t; }
        if (c == '"') {
            ++m_Pos;
            while (m_Pos < m_Src.size() && m_Src[m_Pos] != '"') {
                if (m_Src[m_Pos] == '\\' && m_Pos + 1 < m_Src.size()) {
                    const char e = m_Src[m_Pos + 1];
                    t.text.push_back(e == 'n' ? '\n' : e == 't' ? '\t' : e);
                    m_Pos += 2;
                } else {
                    if (m_Src[m_Pos] == '\n') ++m_Line;
                    t.text.push_back(m_Src[m_Pos++]);
                }
            }
            if (m_Pos < m_Src.size()) ++m_Pos;
            t.kind = Token::String;
            return t;
        }
        if (std::isdigit((unsigned char)c) ||
            (c == '-' && m_Pos + 1 < m_Src.size() && std::isdigit((unsigned char)m_Src[m_Pos + 1]))) {
            std::string s;
            if (c == '-') { s.push_back('-'); ++m_Pos; }
            if (m_Pos + 1 < m_Src.size() && m_Src[m_Pos] == '0' &&
                (m_Src[m_Pos + 1] == 'x' || m_Src[m_Pos + 1] == 'X')) {
                s += "0x"; m_Pos += 2;
                while (m_Pos < m_Src.size() && std::isxdigit((unsigned char)m_Src[m_Pos])) s.push_back(m_Src[m_Pos++]);
            } else {
                while (m_Pos < m_Src.size() && std::isdigit((unsigned char)m_Src[m_Pos])) s.push_back(m_Src[m_Pos++]);
            }
            t.kind = Token::Number; t.text = s; t.value = std::strtoll(s.c_str(), nullptr, 0);
            return t;
        }
        if (std::isalpha((unsigned char)c) || c == '_') {
            while (m_Pos < m_Src.size() &&
                   (std::isalnum((unsigned char)m_Src[m_Pos]) || m_Src[m_Pos] == '_'))
                t.text.push_back(m_Src[m_Pos++]);
            t.kind = Token::Word;
            return t;
        }
        t.kind = Token::Word; t.text = std::string(1, c); ++m_Pos;   // неожиданный символ - ошибка выше
        return t;
    }

    const std::string& m_Src;
    size_t m_Pos  = 0;
    int    m_Line = 1;
    bool   m_HasPeek = false;
    Token  m_Peek;
};

struct Parser {
    Lex&         lex;
    std::string& err;

    bool Fail(const Token& at, const std::string& msg) {
        err = "line " + std::to_string(at.line) + ": " + msg;
        return false;
    }
    bool Int(const char* what, int& out) {
        Token t = lex.Next();
        if (t.kind != Token::Number) return Fail(t, std::string(what) + ": expected a number");
        out = (int)t.value; return true;
    }
    bool Str(const char* what, std::string& out) {
        Token t = lex.Next();
        if (t.kind != Token::String) return Fail(t, std::string(what) + ": expected \"string\"");
        out = t.text; return true;
    }
    bool Bool(const char* what, bool& out) {
        Token t = lex.Next();
        if (t.kind == Token::Word && (t.text == "true" || t.text == "false")) { out = t.text == "true"; return true; }
        if (t.kind == Token::Number) { out = t.value != 0; return true; }
        return Fail(t, std::string(what) + ": expected true/false");
    }
    bool Char(const char* what, uint32_t& out) {
        Token t = lex.Next();
        std::vector<uint32_t> cps;
        if (t.kind == Token::String) DecodeUtf8(t.text, cps);
        if (cps.size() != 1) return Fail(t, std::string(what) + ": expected one character in quotes");
        out = cps[0]; return true;
    }
    bool Expect(Token::K k, const char* what) {
        Token t = lex.Next();
        if (t.kind != k) return Fail(t, std::string("expected ") + what);
        return true;
    }

    // glyph "c" [rect X Y W H | sprite "name" | image "x.png"] [offset DX DY] [advance N]
    // where: 0 - верхний уровень, 1 - sheet { }, 2 - atlas { }.
    bool GlyphOverrideBody(GlyphOverride& g, int where) {
        g.line = lex.Peek().line;
        if (!Char("glyph", g.codepoint)) return false;
        auto source = [&]() { return g.hasRect || !g.sprite.empty() || !g.image.empty(); };
        for (;;) {
            const Token& p = lex.Peek();
            if (p.kind != Token::Word) return true;
            if (p.text == "rect") {
                Token t = lex.Next();
                if (where == 0) return Fail(t, "glyph rect goes inside sheet \"x.png\" { } or atlas \"x.spriteatlas\" { }");
                if (source()) return Fail(t, "glyph: one picture per glyph - rect, sprite or image");
                g.hasRect = true;
                if (!Int("rect", g.rx) || !Int("rect", g.ry) || !Int("rect", g.rw) || !Int("rect", g.rh)) return false;
            } else if (p.text == "sprite") {
                Token t = lex.Next();
                if (where != 2) return Fail(t, "glyph sprite goes inside atlas \"x.spriteatlas\" { }");
                if (source()) return Fail(t, "glyph: one picture per glyph - rect, sprite or image");
                if (!Str("sprite", g.sprite)) return false;
            } else if (p.text == "image") {
                Token t = lex.Next();
                if (where != 0) return Fail(t, "glyph image is a separate file - put it outside sheet / atlas { }");
                if (type != FontType::Bitmap) return Fail(t, "glyph image: only a bitmap font takes glyph pictures");
                if (source()) return Fail(t, "glyph: one picture per glyph - rect, sprite or image");
                if (!Str("image", g.image)) return false;
            } else if (p.text == "offset") {
                lex.Next();
                if (!Int("offset", g.dx) || !Int("offset", g.dy)) return false;
            } else if (p.text == "advance") {
                lex.Next();
                int a = 0; if (!Int("advance", a)) return false;
                g.advance = a;
            } else {
                return true;
            }
        }
    }

    // grid W H [offset X Y] [spacing X Y] - новая сетка; chars "..." - в последнюю.
    bool GridHeader(Sheet& s, int line) {
        GridSection g;
        g.line = line;
        if (!Int("grid", g.cellW) || !Int("grid", g.cellH)) return false;
        for (;;) {
            const Token& p = lex.Peek();
            if (p.kind == Token::Word && p.text == "offset") {
                lex.Next(); if (!Int("offset", g.offsetX) || !Int("offset", g.offsetY)) return false;
            } else if (p.kind == Token::Word && p.text == "spacing") {
                lex.Next(); if (!Int("spacing", g.spacingX) || !Int("spacing", g.spacingY)) return false;
            } else break;
        }
        s.grids.push_back(std::move(g));
        return true;
    }
    bool CharsLine(Sheet& s, const Token& at) {
        std::string str; if (!Str("chars", str)) return false;
        if (s.grids.empty()) return Fail(at, "chars need a grid before them: grid W H [offset X Y]");
        DecodeUtf8(str, s.grids.back().chars);
        return true;
    }

    // sheet "x.png" { } / atlas "x.spriteatlas" { } - одинаковое тело.
    bool Block(Sheet& s, bool atlas, int line) {
        const char* what = atlas ? "atlas" : "sheet";
        s.line = line;
        if (!Str(what, s.path)) return false;
        if (!Expect(Token::LBrace, atlas ? "'{' after atlas \"x.spriteatlas\"" : "'{' after sheet \"file\"")) return false;
        for (;;) {
            Token t = lex.Next();
            if (t.kind == Token::RBrace) return true;
            if (t.kind != Token::Word) return Fail(t, std::string(what) + ": expected a directive");
            if (t.text == "grid") {
                if (!GridHeader(s, t.line)) return false;
            } else if (t.text == "chars") {
                if (!CharsLine(s, t)) return false;
            } else if (t.text == "baseline") {
                int v = 0; if (!Int("baseline", v)) return false; s.baseline = v;
            } else if (t.text == "glyph") {
                GlyphOverride g; if (!GlyphOverrideBody(g, atlas ? 2 : 1)) return false;
                s.glyphs.push_back(g);
            } else {
                return Fail(t, std::string(what) + ": unknown directive '" + t.text + "'");
            }
        }
    }

    bool Type(FontAsset& a) {
        Token t = lex.Next();
        if (t.kind != Token::Word || t.text != "type")
            return Fail(t, "a font starts with its type: type sdf | bitmap");
        Token v = lex.Next();
        if      (v.text == "sdf")    a.type = FontType::Sdf;
        else if (v.text == "bitmap") a.type = FontType::Bitmap;
        else if (v.text == "sprite")
            return Fail(v, "type sprite is part of bitmap now: type bitmap + atlas \"x.spriteatlas\" { ... }");
        else return Fail(v, "type: expected sdf | bitmap");
        type = a.type;
        return true;
    }

    bool Font(FontAsset& a) {
        Token t = lex.Next();
        if (t.kind != Token::Word || t.text != "font") return Fail(t, "expected 'font'");
        if (!Str("font", a.name)) return false;
        if (!Expect(Token::LBrace, "'{'")) return false;
        if (!Type(a)) return false;
        for (;;) {
            t = lex.Next();
            if (t.kind == Token::RBrace) return true;
            if (t.kind != Token::Word) return Fail(t, "expected a directive");
            const std::string& d = t.text;
            a.uses.push_back({ d, t.line });
            if (d == "type") return Fail(t, "type is given twice");
            else if (d == "render")
                return Fail(t, "'render' was replaced by the font type: type sdf, or type bitmap "
                               "(+ filter linear for smooth anti-aliased glyphs)");
            else if (d == "source") { if (!Str("source", a.ttfPath)) return false; }
            else if (d == "pixel_size" || d == "pixelSize") {
                a.uses.back().name = "pixel_size";
                int v = 0; if (!Int("pixel_size", v)) return false; a.pixelSize = (float)v;
            }
            else if (d == "padding")  { if (!Int("padding", a.padding)) return false; }
            else if (d == "max_size") { if (!Int("max_size", a.maxSize)) return false; }
            else if (d == "kerning")  { if (!Bool("kerning", a.ttfKerning)) return false; }
            else if (d == "atlas") {
                if (lex.Peek().kind == Token::Number)
                    return Fail(t, "'atlas <size>' was renamed to 'max_size <size>' "
                                   "(atlas \"x.spriteatlas\" { } takes glyphs from a sprite atlas)");
                Sheet s; if (!Block(s, true, t.line)) return false; a.atlases.push_back(std::move(s));
            }
            else if (d == "glyphs") {
                if (!Expect(Token::LBrace, "'{' after glyphs")) return false;
                for (;;) {
                    Token g = lex.Next();
                    if (g.kind == Token::RBrace) break;
                    if (g.kind == Token::Word && g.text == "range") {
                        int lo = 0, hi = 0;
                        if (!Int("range", lo) || !Int("range", hi)) return false;
                        if (hi < lo) return Fail(g, "range: end < start");
                        a.ranges.push_back({ (uint32_t)lo, (uint32_t)hi });
                    } else if (g.kind == Token::Word && g.text == "chars") {
                        std::string s; if (!Str("chars", s)) return false;
                        DecodeUtf8(s, a.explicitChars);
                    } else {
                        return Fail(g, "glyphs: expected range or chars");
                    }
                }
            }
            else if (d == "sheet")  { Sheet s; if (!Block(s, false, t.line)) return false; a.sheets.push_back(std::move(s)); }
            else if (d == "bmfont") { if (!Str("bmfont", a.bmfontPath)) return false; }
            else if (d == "grid" || d == "chars")
                return Fail(t, "'" + d + "' goes inside sheet \"x.png\" { } or atlas \"x.spriteatlas\" { }");
            else if (d == "baseline")       { int v; if (!Int(d.c_str(), v)) return false; a.baseline = v; }
            else if (d == "letter_spacing") { int v; if (!Int(d.c_str(), v)) return false; a.letterSpacing = v; }
            else if (d == "space_width")    { int v; if (!Int(d.c_str(), v)) return false; a.spaceWidth = v; }
            else if (d == "line_height")    { int v; if (!Int(d.c_str(), v)) return false; a.lineHeight = v; }
            else if (d == "proportional")   { if (!Bool(d.c_str(), a.proportional)) return false; }
            else if (d == "case_fallback")  { if (!Bool(d.c_str(), a.caseFallback)) return false; }
            else if (d == "color") {
                Token v = lex.Next();
                if (v.text == "auto") a.color = ColorMode::Auto;
                else if (v.text == "mono") a.color = ColorMode::Mono;
                else if (v.text == "keep") a.color = ColorMode::Keep;
                else return Fail(v, "color: expected auto | mono | keep");
            }
            else if (d == "filter") {
                Token v = lex.Next();
                if (v.text == "nearest") a.filter = Filter::Nearest;
                else if (v.text == "linear") a.filter = Filter::Linear;
                else return Fail(v, "filter: expected nearest | linear");
            }
            else if (d == "kern") {
                Token v = lex.Next();
                std::vector<uint32_t> cps;
                if (v.kind == Token::String) DecodeUtf8(v.text, cps);
                if (cps.size() != 2) return Fail(v, "kern: expected a pair of characters, e.g. kern \"AV\" -1");
                Kern k; k.first = cps[0]; k.second = cps[1];
                if (!Int("kern", k.amount)) return false;
                a.kerns.push_back(k);
            }
            else if (d == "glyph") {
                GlyphOverride g; if (!GlyphOverrideBody(g, 0)) return false;
                (g.image.empty() ? a.glyphs : a.images).push_back(g);
            }
            else return Fail(t, "unknown directive '" + d + "'");
        }
    }

    FontType type = FontType::Unset;
};

// Какие директивы к какому типу относятся.
enum Kind : unsigned { kSdf = 1, kBitmap = 2, kAll = kSdf | kBitmap };
struct Rule { const char* name; unsigned kinds; };
constexpr Rule kRules[] = {
    { "source",         kAll },
    { "pixel_size",     kAll },
    { "padding",        kSdf },
    { "kerning",        kAll },
    { "glyphs",         kAll },
    { "max_size",       kAll },
    { "sheet",          kBitmap },
    { "bmfont",         kBitmap },
    { "atlas",          kBitmap },
    { "baseline",       kBitmap },
    { "letter_spacing", kBitmap },
    { "space_width",    kBitmap },
    { "proportional",   kBitmap },
    { "color",          kBitmap },
    { "filter",         kBitmap },
    { "line_height",    kAll },
    { "case_fallback",  kAll },
    { "kern",           kAll },
    { "glyph",          kAll },
};
// Директивы TTF-источника: без source "x.ttf" им не к чему относиться.
constexpr const char* kTtfOnly[] = { "pixel_size", "kerning", "glyphs" };

unsigned KindOf(const FontAsset& a) { return a.type == FontType::Sdf ? kSdf : kBitmap; }

std::string Hint(const std::string& d) {
    if (d == "padding") return " (padding is the SDF spread)";
    if (d == "sheet" || d == "atlas" || d == "bmfont")
        return " (SDF glyphs come from a TTF only; pictures and atlases need type bitmap)";
    return "";
}

} // namespace

void DecodeUtf8(const std::string& s, std::vector<uint32_t>& out) {
    for (size_t i = 0; i < s.size(); ) {
        const uint8_t b0 = (uint8_t)s[i];
        if (b0 < 0x80) { out.push_back(b0); ++i; continue; }
        int n = 0; uint32_t cp = 0;
        if ((b0 & 0xE0) == 0xC0)      { n = 1; cp = b0 & 0x1F; }
        else if ((b0 & 0xF0) == 0xE0) { n = 2; cp = b0 & 0x0F; }
        else if ((b0 & 0xF8) == 0xF0) { n = 3; cp = b0 & 0x07; }
        else { out.push_back('?'); ++i; continue; }
        if (i + n >= s.size()) { out.push_back('?'); break; }   // обрезанная последовательность
        bool ok = true;
        for (int k = 1; k <= n; ++k) {
            const uint8_t bk = (uint8_t)s[i + k];
            if ((bk & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (bk & 0x3F);
        }
        out.push_back(ok ? cp : '?');
        i += ok ? n + 1 : 1;
    }
}

std::string CharName(uint32_t cp) {
    std::string s;
    if (cp < 0x80) { s.push_back(char(cp)); }
    else if (cp < 0x800) { s.push_back(char(0xC0 | (cp >> 6))); s.push_back(char(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) {
        s.push_back(char(0xE0 | (cp >> 12))); s.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        s.push_back(char(0xF0 | (cp >> 18))); s.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back(char(0x80 | ((cp >> 6) & 0x3F))); s.push_back(char(0x80 | (cp & 0x3F)));
    }
    return "'" + s + "'";
}

const char* FontKindName(const FontAsset& a) { return a.type == FontType::Sdf ? "sdf" : "bitmap"; }

std::string FontSourcesText(const FontAsset& a) {
    std::string s;
    auto add = [&](const std::string& x) { s += (s.empty() ? "" : " + ") + x; };
    auto count = [](size_t n, const char* one, const char* many) {
        return n == 1 ? std::string("1 ") + one : std::to_string(n) + " " + many;
    };
    if (!a.ttfPath.empty())    add("TTF");
    if (!a.bmfontPath.empty()) add("BMFont");
    if (!a.sheets.empty())     add(count(a.sheets.size(), "sheet", "sheets"));
    if (!a.images.empty())     add(count(a.images.size(), "image", "images"));
    if (!a.atlases.empty())    add(count(a.atlases.size(), "atlas", "atlases"));
    return s;
}

bool ParseFontAsset(const std::string& text, FontAsset& out, std::string& err) {
    Lex lex(text);
    Parser p{ lex, err };
    if (!p.Font(out)) return false;

    // Директивы, не относящиеся к этому типу, - ошибка с подсказкой.
    const unsigned kind = KindOf(out);
    for (const auto& u : out.uses) {
        for (const Rule& r : kRules) {
            if (u.name != r.name || (r.kinds & kind)) continue;
            err = "line " + std::to_string(u.line) + ": '" + u.name + "' does not apply to " +
                  (kind == kSdf ? "an sdf font - it is for bitmap" : "a bitmap font - it is for sdf") + Hint(u.name);
            return false;
        }
        if (out.ttfPath.empty())
            for (const char* d : kTtfOnly)
                if (u.name == d) {
                    err = "line " + std::to_string(u.line) + ": '" + u.name + "' belongs to a TTF source "
                          "(source \"x.ttf\") - this font has none";
                    return false;
                }
    }

    if (out.type == FontType::Sdf && out.ttfPath.empty()) {
        err = "an sdf font needs source \"x.ttf\" (TTF/OTF)"; return false;
    }
    if (out.type == FontType::Bitmap) {
        if (out.ttfPath.empty() && out.bmfontPath.empty() && out.sheets.empty() &&
            out.atlases.empty() && out.images.empty()) {
            err = "a bitmap font needs glyphs: source \"x.ttf\", bmfont \"x.fnt\", sheet \"x.png\" { }, "
                  "atlas \"x.spriteatlas\" { } or glyph \"c\" image \"x.png\"";
            return false;
        }
        if (!out.ttfPath.empty() && !out.bmfontPath.empty()) {
            err = "source (TTF) and bmfont both set line metrics - pick one (sheets, atlases and images mix with either)";
            return false;
        }
    }
    if (!out.ttfPath.empty() && out.ranges.empty() && out.explicitChars.empty()) {
        err = "a TTF font needs glyphs { range ... / chars \"...\" }"; return false;
    }
    if (out.maxSize < 64 || out.maxSize > 16384) { err = "max_size: expected 64..16384"; return false; }
    return true;
}

} // namespace Fire2D::Fontc
