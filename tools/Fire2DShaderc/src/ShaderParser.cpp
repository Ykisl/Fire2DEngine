// =========================================================================
// Recursive-descent парсер .shader-формата. Без зависимостей, ~500 строк.
//
// Грамматика (BNF):
//
//   shader-file   = "shader" string '{' shader-body '}'
//   shader-body   = (properties | subshader | fallback)*
//
//   properties   = "properties" '{' property* '}'
//   property     = ident '(' string ',' prop-type ')' '=' default
//   prop-type    = "Float" | "Range" '(' num ',' num ')' | "Color" | "Vector" | "2D"
//   default      = num | tuple | string
//
//   subshader    = "subshader" '{' subshader-body '}'
//   subshader-body = (tags | pass)*
//
//   tags         = "tags" '{' (string '=' string)* '}'
//
//   pass         = "pass" string? '{' pass-body '}'
//   pass-body    = (tags | state-line | stencil-block | hlslprogram)*
//                  ; tags pass'а: "LightMode" = Forward | ShadowCaster | DepthNormals
//   state-line   = "blend"   factor factor (',' factor factor)?
//                | "blendop" op (',' op)?
//                | "cull"    ("off"|"front"|"back")
//                | "zwrite"  ("on"|"off")
//                | "ztest"   compare-op
//   stencil-block = "stencil" '{' (stencil-line)* '}'
//   hlslprogram  = "hlslprogram" '{' raw-text '}'   ; raw до закр.скобки на уровне 0
//
//   fallback     = "fallback" string
//
// Все ключевые слова case-insensitive (ShaderLab-стиль). Имена properties
// и пользовательских строк - case-sensitive.
// =========================================================================

#include "ShaderParser.h"

#include "LitInjector.h"

#include "Fire2D/Graphics/ShaderLightMode.h"

#include <cctype>
#include <charconv>
#include <utility>

namespace Fire2D::Shaderc {

namespace {

// -------------------------------------------------------------------------
// Lexer-ish state - посимвольный курсор с трекингом line/column.
// -------------------------------------------------------------------------

struct Cursor {
    std::string_view src;
    size_t           pos    = 0;
    uint32_t         line   = 1;
    uint32_t         column = 1;

    bool   Eof() const             { return pos >= src.size(); }
    char   Peek(size_t o = 0) const{ return pos + o < src.size() ? src[pos + o] : '\0'; }
    void   Advance() {
        if (Eof()) return;
        const char c = src[pos++];
        if (c == '\n') { ++line; column = 1; }
        else           { ++column; }
    }
};

static bool IsIdentStart(char c) { return std::isalpha((unsigned char)c) || c == '_'; }
static bool IsIdentCont (char c) { return std::isalnum((unsigned char)c) || c == '_'; }

static std::string Lower(std::string_view s) {
    std::string r(s);
    for (auto& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

static bool IEquals(std::string_view a, std::string_view b) {
    return Lower(a) == Lower(b);
}

// -------------------------------------------------------------------------
// Skip whitespace + // и /* */ комментарии.
// -------------------------------------------------------------------------

static void SkipWs(Cursor& c) {
    while (!c.Eof()) {
        const char ch = c.Peek();
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            c.Advance();
        } else if (ch == '/' && c.Peek(1) == '/') {
            while (!c.Eof() && c.Peek() != '\n') c.Advance();
        } else if (ch == '/' && c.Peek(1) == '*') {
            c.Advance(); c.Advance();
            while (!c.Eof() && !(c.Peek() == '*' && c.Peek(1) == '/')) c.Advance();
            if (!c.Eof()) { c.Advance(); c.Advance(); }
        } else {
            break;
        }
    }
}

// -------------------------------------------------------------------------
// Атомарные парсеры. Возвращают bool «удалось» - если нет, ничего не сдвигают.
// -------------------------------------------------------------------------

static bool MatchChar(Cursor& c, char expected) {
    SkipWs(c);
    if (c.Peek() == expected) { c.Advance(); return true; }
    return false;
}

static bool MatchKeyword(Cursor& c, std::string_view kw) {
    SkipWs(c);
    if (c.pos + kw.size() > c.src.size()) return false;
    auto slice = c.src.substr(c.pos, kw.size());
    if (!IEquals(slice, kw)) return false;
    // Не должно продолжаться идентификатором: matchKeyword("blend") не должен
    // съесть начало "blender".
    char next = c.Peek(kw.size());
    if (IsIdentCont(next)) return false;
    for (size_t i = 0; i < kw.size(); ++i) c.Advance();
    return true;
}

static std::optional<std::string> ParseIdent(Cursor& c) {
    SkipWs(c);
    if (!IsIdentStart(c.Peek())) return std::nullopt;
    std::string out;
    while (!c.Eof() && IsIdentCont(c.Peek())) { out.push_back(c.Peek()); c.Advance(); }
    return out;
}

static std::optional<std::string> ParseString(Cursor& c) {
    SkipWs(c);
    if (c.Peek() != '"') return std::nullopt;
    c.Advance();
    std::string out;
    while (!c.Eof() && c.Peek() != '"') {
        if (c.Peek() == '\\' && c.Peek(1) != '\0') {
            c.Advance();
            char esc = c.Peek();
            switch (esc) {
                case 'n':  out.push_back('\n'); break;
                case 't':  out.push_back('\t'); break;
                case '\\': out.push_back('\\'); break;
                case '"':  out.push_back('"');  break;
                default:   out.push_back(esc);  break;
            }
            c.Advance();
        } else {
            out.push_back(c.Peek());
            c.Advance();
        }
    }
    if (c.Eof()) return std::nullopt;          // unterminated
    c.Advance();                               // закрывающая "
    return out;
}

static std::optional<float> ParseNumber(Cursor& c) {
    SkipWs(c);
    const size_t start = c.pos;
    if (c.Peek() == '+' || c.Peek() == '-') c.Advance();
    bool anyDigit = false;
    while (std::isdigit((unsigned char)c.Peek())) { c.Advance(); anyDigit = true; }
    if (c.Peek() == '.') {
        c.Advance();
        while (std::isdigit((unsigned char)c.Peek())) { c.Advance(); anyDigit = true; }
    }
    if (c.Peek() == 'e' || c.Peek() == 'E') {
        c.Advance();
        if (c.Peek() == '+' || c.Peek() == '-') c.Advance();
        while (std::isdigit((unsigned char)c.Peek())) c.Advance();
    }
    if (!anyDigit) { c.pos = start; return std::nullopt; }
    float v = 0.0f;
    auto* begin = c.src.data() + start;
    auto* end   = c.src.data() + c.pos;
    std::from_chars(begin, end, v);
    return v;
}

// -------------------------------------------------------------------------
// Высокоуровневые конструкции. Возвращают ParseError на любую ошибку.
// -------------------------------------------------------------------------

#define EXPECT(cond, msg)                                                   \
    do { if (!(cond)) {                                                     \
        return std::unexpected(ParseError{ msg, c.line, c.column });        \
    } } while (0)

static std::expected<ShaderProperty, ParseError> ParseProperty(Cursor& c) {
    ShaderProperty p;

    auto name = ParseIdent(c);
    EXPECT(name.has_value(), "expected property identifier");
    p.name = *std::move(name);

    EXPECT(MatchChar(c, '('), "expected '(' after property name");

    auto display = ParseString(c);
    EXPECT(display.has_value(), "expected display-name string");
    p.displayName = *std::move(display);

    EXPECT(MatchChar(c, ','), "expected ',' between display name and type");

    // Тип property - может начинаться с цифры ("2D" для Texture2D).
    // Это исключение из обычной грамматики идентификаторов.
    SkipWs(c);
    std::string typeName;
    while (!c.Eof() && IsIdentCont(c.Peek())) {
        typeName.push_back(c.Peek());
        c.Advance();
    }
    EXPECT(!typeName.empty(), "expected property type");
    const std::string t = Lower(typeName);
    if      (t == "float")  p.type = PropertyType::Float;
    else if (t == "color")  p.type = PropertyType::Color;
    else if (t == "vector") p.type = PropertyType::Vector;
    else if (t == "2d")     p.type = PropertyType::Texture2D;
    else if (t == "range") {
        p.type = PropertyType::Range;
        EXPECT(MatchChar(c, '('), "expected '(' after Range");
        auto a = ParseNumber(c); EXPECT(a.has_value(), "expected Range min");
        EXPECT(MatchChar(c, ','), "expected ',' in Range");
        auto b = ParseNumber(c); EXPECT(b.has_value(), "expected Range max");
        EXPECT(MatchChar(c, ')'), "expected ')' after Range");
        p.rangeMin = *a; p.rangeMax = *b;
    } else {
        return std::unexpected(ParseError{ "unknown property type: " + typeName, c.line, c.column });
    }

    EXPECT(MatchChar(c, ')'), "expected ')' after property type");
    EXPECT(MatchChar(c, '='), "expected '=' before property default value");

    // Дефолт: число | (a, b, c, d) | "string"
    SkipWs(c);
    if (c.Peek() == '(') {
        c.Advance();
        Vec4Lit tuple{};
        float* arr[4] = { &tuple.x, &tuple.y, &tuple.z, &tuple.w };
        for (int i = 0; i < 4; ++i) {
            auto v = ParseNumber(c);
            EXPECT(v.has_value(), "expected number in tuple default");
            *arr[i] = *v;
            if (i < 3) EXPECT(MatchChar(c, ','), "expected ',' in tuple default");
        }
        EXPECT(MatchChar(c, ')'), "expected ')' after tuple default");
        p.defaultValue.value = tuple;
    } else if (c.Peek() == '"') {
        auto s = ParseString(c);
        EXPECT(s.has_value(), "expected string default");
        p.defaultValue.value = *std::move(s);
    } else {
        auto n = ParseNumber(c);
        EXPECT(n.has_value(), "expected default value");
        p.defaultValue.value = *n;
    }

    // Опциональный блок options после default - только для Texture2D-property.
    // Синтаксис: { Filter=Nearest, Wrap=Repeat, Mips=Off } (запятые опц.).
    SkipWs(c);
    if (p.type == PropertyType::Texture2D && c.Peek() == '{') {
        c.Advance();
        TextureOptions opts;
        while (true) {
            SkipWs(c);
            if (c.Peek() == '}') { c.Advance(); break; }
            auto key = ParseIdent(c);
            EXPECT(key.has_value(), "expected option name in texture options");
            EXPECT(MatchChar(c, '='), "expected '=' after option name");
            auto val = ParseIdent(c);
            EXPECT(val.has_value(), "expected option value");
            const std::string k = Lower(*key);
            const std::string v = Lower(*val);
            if (k == "filter") {
                if      (v == "nearest") opts.filter = TextureOptions::Filter::Nearest;
                else if (v == "linear")  opts.filter = TextureOptions::Filter::Linear;
                else return std::unexpected(ParseError{
                    "unknown Filter value: " + *val, c.line, c.column });
            } else if (k == "wrap") {
                if      (v == "clamp" || v == "clamptoedge") opts.wrap = TextureOptions::Wrap::ClampToEdge;
                else if (v == "repeat")                      opts.wrap = TextureOptions::Wrap::Repeat;
                else if (v == "mirror" || v == "mirroredrepeat")
                                                              opts.wrap = TextureOptions::Wrap::MirroredRepeat;
                else return std::unexpected(ParseError{
                    "unknown Wrap value: " + *val, c.line, c.column });
            } else if (k == "mips") {
                if      (v == "on"  || v == "true")  opts.mipmaps = true;
                else if (v == "off" || v == "false") opts.mipmaps = false;
                else return std::unexpected(ParseError{
                    "unknown Mips value: " + *val, c.line, c.column });
            } else {
                return std::unexpected(ParseError{
                    "unknown texture option: " + *key, c.line, c.column });
            }
            // Запятая между опциями опциональна.
            SkipWs(c);
            if (c.Peek() == ',') c.Advance();
        }
        p.textureOpts = opts;
    }

    return p;
}

static std::expected<std::vector<ShaderProperty>, ParseError>
ParsePropertiesBlock(Cursor& c) {
    EXPECT(MatchChar(c, '{'), "expected '{' after 'properties'");
    std::vector<ShaderProperty> out;
    while (true) {
        SkipWs(c);
        if (c.Peek() == '}') { c.Advance(); break; }
        auto prop = ParseProperty(c);
        if (!prop) return std::unexpected(prop.error());
        out.push_back(*std::move(prop));
    }
    return out;
}

// -------------------------------------------------------------------------
// Pass-блок: render state lines + stencil block + hlslprogram block.
// -------------------------------------------------------------------------

// Извлечь содержимое { ... } на текущем уровне как raw-текст.
// Используется для hlslprogram - внутри может быть всё что угодно, не парсим.
static std::expected<std::string, ParseError> ParseRawBlock(Cursor& c) {
    SkipWs(c);
    EXPECT(c.Peek() == '{', "expected '{' for raw block");
    c.Advance();
    int depth = 1;
    std::string body;
    while (!c.Eof() && depth > 0) {
        const char ch = c.Peek();
        if (ch == '{') ++depth;
        if (ch == '}') {
            --depth;
            if (depth == 0) break;
        }
        body.push_back(ch);
        c.Advance();
    }
    EXPECT(c.Peek() == '}', "unterminated raw block");
    c.Advance();
    return body;
}

static std::expected<ShaderProgram, ParseError> ParseHlslProgram(Cursor& c) {
    auto raw = ParseRawBlock(c);
    if (!raw) return std::unexpected(raw.error());

    ShaderProgram p;
    p.language = ShaderLanguage::HLSL;
    p.source   = *std::move(raw);

    // Сканируем #pragma директивы. Они влияют на семантику, остальное -
    // обычный HLSL и попадёт в glslang как есть.
    std::string_view src = p.source;
    size_t i = 0;
    while (i < src.size()) {
        // Пропустить пробелы в начале строки.
        const size_t lineStart = i;
        while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) ++i;

        if (i < src.size() && src[i] == '#') {
            // Найти конец строки.
            const size_t lineEnd = src.find('\n', i);
            const std::string_view line = src.substr(i, (lineEnd == std::string_view::npos ? src.size() : lineEnd) - i);

            // #pragma vertex NAME / #pragma fragment NAME / #pragma multi_compile A B C
            constexpr std::string_view kPragma = "#pragma";
            if (line.size() > kPragma.size() && IEquals(line.substr(0, kPragma.size()), kPragma)) {
                std::string_view rest = line.substr(kPragma.size());
                while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);

                auto eatWord = [&]() -> std::string {
                    std::string w;
                    while (!rest.empty() && !std::isspace((unsigned char)rest.front())) {
                        w.push_back(rest.front()); rest.remove_prefix(1);
                    }
                    while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
                    return w;
                };

                std::string keyword = eatWord();
                if (IEquals(keyword, "vertex")) {
                    p.vertexEntry = eatWord();
                } else if (IEquals(keyword, "fragment")) {
                    p.fragmentEntry = eatWord();
                } else if (IEquals(keyword, "lighting")) {
                    // #pragma lighting Name - своя модель света в FragmentLit (LitInjector).
                    std::string model = eatWord();
                    if (!IsValidLightingModelName(model))
                        return std::unexpected(ParseError{ "#pragma lighting expects a model name "
                            "(the shader defines float3 Lighting<Name>(SurfaceData, Light, InputData)), got '"
                            + model + "'", c.line, c.column });
                } else if (IEquals(keyword, "multi_compile")) {
                    VariantGroup g;
                    while (!rest.empty()) {
                        std::string kw = eatWord();
                        if (kw.empty()) break;
                        g.keywords.push_back(std::move(kw));
                    }
                    if (!g.keywords.empty()) p.variants.push_back(std::move(g));
                }
                // Прочие #pragma - пропускаем (вернутся через source текст к компилятору).
            }
            i = (lineEnd == std::string_view::npos) ? src.size() : lineEnd + 1;
        } else {
            // Не директивная строка - пропускаем до конца строки.
            const size_t lineEnd = src.find('\n', lineStart);
            i = (lineEnd == std::string_view::npos) ? src.size() : lineEnd + 1;
        }
    }

    return p;
}

static std::expected<void, ParseError> ParseStencilBlock(Cursor& c, StencilDirective& out) {
    EXPECT(MatchChar(c, '{'), "expected '{' after 'stencil'");
    out.present = true;

    while (true) {
        SkipWs(c);
        if (c.Peek() == '}') { c.Advance(); return {}; }

        auto key = ParseIdent(c);
        EXPECT(key.has_value(), "expected stencil directive");
        const std::string k = Lower(*key);

        if (k == "ref") {
            auto v = ParseNumber(c); EXPECT(v.has_value(), "expected ref value");
            out.reference = (int)*v;
        } else if (k == "readmask") {
            auto v = ParseNumber(c); EXPECT(v.has_value(), "expected readmask value");
            out.readMask = (int)*v;
        } else if (k == "writemask") {
            auto v = ParseNumber(c); EXPECT(v.has_value(), "expected writemask value");
            out.writeMask = (int)*v;
        } else if (k == "comp") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected compare op");
            out.compare = *std::move(v);
        } else if (k == "pass") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected pass op");
            out.passOp = *std::move(v);
        } else if (k == "fail") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected fail op");
            out.failOp = *std::move(v);
        } else if (k == "zfail") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected zfail op");
            out.depthFailOp = *std::move(v);
        } else {
            return std::unexpected(ParseError{ "unknown stencil directive: " + *key, c.line, c.column });
        }
    }
}

static std::expected<ShaderPass, ParseError> ParsePass(Cursor& c) {
    ShaderPass p;

    // Опциональное имя pass'а.
    SkipWs(c);
    if (c.Peek() == '"') {
        auto s = ParseString(c);
        EXPECT(s.has_value(), "expected pass name string");
        p.name = *std::move(s);
    }

    EXPECT(MatchChar(c, '{'), "expected '{' for pass body");

    while (true) {
        SkipWs(c);
        if (c.Peek() == '}') { c.Advance(); return p; }

        auto kw = ParseIdent(c);
        EXPECT(kw.has_value(), "expected pass directive");
        const std::string k = Lower(*kw);

        if (k == "tags") {
            EXPECT(MatchChar(c, '{'), "expected '{' after 'tags'");
            while (true) {
                SkipWs(c);
                if (c.Peek() == '}') { c.Advance(); break; }
                const auto line = c.line;
                const auto column = c.column;
                auto key = ParseString(c); EXPECT(key.has_value(), "expected tag key string");
                EXPECT(MatchChar(c, '='), "expected '=' in tag");
                auto val = ParseString(c); EXPECT(val.has_value(), "expected tag value string");
                if (*key == "LightMode" && !Graphics::ParseShaderLightMode(*val))
                    return std::unexpected(ParseError{ "unknown LightMode \"" + *val +
                        "\" - expected Forward | ShadowCaster | DepthNormals", line, column });
                bool replaced = false;
                for (auto& [k2, v2] : p.tags)
                    if (k2 == *key) { v2 = *val; replaced = true; }
                if (!replaced) p.tags.emplace_back(*key, *val);
            }
        } else if (k == "blend") {
            p.state.blend.enabled = true;
            auto a = ParseIdent(c); EXPECT(a.has_value(), "expected blend src factor");
            auto b = ParseIdent(c); EXPECT(b.has_value(), "expected blend dst factor");
            p.state.blend.srcColor = *std::move(a);
            p.state.blend.dstColor = *std::move(b);
            // Опц. отдельный alpha: blend Src Dst, SrcA DstA
            SkipWs(c);
            if (c.Peek() == ',') {
                c.Advance();
                auto sa = ParseIdent(c); EXPECT(sa.has_value(), "expected blend src alpha");
                auto da = ParseIdent(c); EXPECT(da.has_value(), "expected blend dst alpha");
                p.state.blend.srcAlpha = *std::move(sa);
                p.state.blend.dstAlpha = *std::move(da);
            } else {
                p.state.blend.srcAlpha = p.state.blend.srcColor;
                p.state.blend.dstAlpha = p.state.blend.dstColor;
            }
        } else if (k == "blendop") {
            // BlendOp Op            -> один op на color и alpha
            // BlendOp OpColor, OpA  -> раздельные. Требует blend (Unity-parity):
            // op сериализуется только если pass объявил `blend ...` (packager
            // предупреждает, если blendop встретился без blend).
            p.state.blend.opSpecified = true;
            auto a = ParseIdent(c); EXPECT(a.has_value(), "expected blend op");
            p.state.blend.opColor = *std::move(a);
            SkipWs(c);
            if (c.Peek() == ',') {
                c.Advance();
                auto b = ParseIdent(c); EXPECT(b.has_value(), "expected blend alpha op");
                p.state.blend.opAlpha = *std::move(b);
            } else {
                p.state.blend.opAlpha = p.state.blend.opColor;
            }
        } else if (k == "cull") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected cull mode");
            p.state.cull.mode = *std::move(v);
        } else if (k == "zwrite") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected zwrite on|off");
            p.state.depth.zwrite = IEquals(*v, "on");
        } else if (k == "ztest") {
            auto v = ParseIdent(c); EXPECT(v.has_value(), "expected ztest compare op");
            p.state.depth.ztest = *std::move(v);
        } else if (k == "stencil") {
            auto r = ParseStencilBlock(c, p.state.stencil);
            if (!r) return std::unexpected(r.error());
        } else if (k == "hlslprogram") {
            auto prog = ParseHlslProgram(c);
            if (!prog) return std::unexpected(prog.error());
            p.program = *std::move(prog);
        } else {
            return std::unexpected(ParseError{ "unknown pass directive: " + *kw, c.line, c.column });
        }
    }
}

static std::expected<SubShader, ParseError> ParseSubShader(Cursor& c) {
    SubShader s;
    EXPECT(MatchChar(c, '{'), "expected '{' after 'subshader'");

    while (true) {
        SkipWs(c);
        if (c.Peek() == '}') { c.Advance(); return s; }

        auto kw = ParseIdent(c);
        EXPECT(kw.has_value(), "expected subshader directive");
        const std::string k = Lower(*kw);

        if (k == "tags") {
            EXPECT(MatchChar(c, '{'), "expected '{' after 'tags'");
            while (true) {
                SkipWs(c);
                if (c.Peek() == '}') { c.Advance(); break; }
                auto key = ParseString(c); EXPECT(key.has_value(), "expected tag key string");
                EXPECT(MatchChar(c, '='), "expected '=' in tag");
                auto val = ParseString(c); EXPECT(val.has_value(), "expected tag value string");
                s.tags[*key] = *val;
            }
        } else if (k == "pass") {
            auto pass = ParsePass(c);
            if (!pass) return std::unexpected(pass.error());
            s.passes.push_back(*std::move(pass));
        } else {
            return std::unexpected(ParseError{ "unknown subshader directive: " + *kw, c.line, c.column });
        }
    }
}

} // namespace

// =========================================================================
// Entry point
// =========================================================================

std::expected<ShaderAsset, ParseError>
ParseShader(std::string_view source, std::string_view sourcePath) {
    Cursor c{ source };

    ShaderAsset asset;
    asset.sourcePath = std::string(sourcePath);

    EXPECT(MatchKeyword(c, "shader"), "expected top-level 'shader' keyword");

    auto name = ParseString(c);
    EXPECT(name.has_value(), "expected shader name string");
    asset.name = *std::move(name);

    EXPECT(MatchChar(c, '{'), "expected '{' after shader name");

    while (true) {
        SkipWs(c);
        if (c.Peek() == '}') { c.Advance(); break; }

        auto kw = ParseIdent(c);
        EXPECT(kw.has_value(), "expected shader-level directive");
        const std::string k = Lower(*kw);

        if (k == "properties") {
            auto props = ParsePropertiesBlock(c);
            if (!props) return std::unexpected(props.error());
            asset.properties = *std::move(props);
        } else if (k == "subshader") {
            auto sub = ParseSubShader(c);
            if (!sub) return std::unexpected(sub.error());
            asset.subShaders.push_back(*std::move(sub));
        } else if (k == "fallback") {
            auto s = ParseString(c);
            EXPECT(s.has_value(), "expected fallback shader name");
            asset.fallback = *std::move(s);
        } else {
            return std::unexpected(ParseError{ "unknown top-level directive: " + *kw, c.line, c.column });
        }
    }

    SkipWs(c);
    EXPECT(c.Eof(), "trailing tokens after shader body");
    return asset;
}

} // namespace Fire2D::Shaderc
