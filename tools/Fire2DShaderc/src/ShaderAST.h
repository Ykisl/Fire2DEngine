#pragma once

// =========================================================================
// AST для .shader-файла. Это outputs парсера и inputs всех последующих
// стадий (компиляция, транспиляция, упаковка).
//
// Структура повторяет грамматику .shader:
//
//   shader "Name" {
//       properties { ... }
//       subshader  { tags{...} pass{...} pass{...} }
//       subshader  { ... }
//       fallback "Other"
//   }
//
// Все строки - std::string (а не string_view), т.к. AST переживает
// исходный буфер: исходник прочитан и распарсен, дальше работаем с AST.
// =========================================================================

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <utility>
#include <vector>

namespace Fire2D::Shaderc {

// Простая 4-float запись для default-значений Color/Vector. Не используем
// std::array из-за совместимости std::variant в некоторых stdlib (GCC 15.2).
struct Vec4Lit {
    float x = 0, y = 0, z = 0, w = 0;
};

// -------------------------------------------------------------------------
// Properties
// -------------------------------------------------------------------------

enum class PropertyType : uint8_t {
    Float,     // _X("display", Float)        = 1.0
    Range,     // _X("display", Range(0, 1))  = 0.5
    Color,     // _X("display", Color)        = (1, 1, 1, 1)
    Vector,    // _X("display", Vector)       = (1, 2, 3, 4)
    Texture2D, // _X("display", 2D)           = "white"
};

// Дефолтное значение property - типизированный variant. Парсер кладёт
// сюда то, что нашёл после `=`.
struct PropertyDefault {
    std::variant<
        std::monostate,                 // нет дефолта
        float,                          // Float, Range
        Vec4Lit,                        // Color, Vector
        std::string                     // Texture2D ("white" | "black" | "gray" | путь)
    > value;
};

// Опции загрузки для Texture2D-property - задаются в .shader как
// `{ Filter=Nearest, Wrap=Repeat, Mips=Off }` после default-значения.
// Применяются ТОЛЬКО к дефолтной текстуре (file path / built-in white);
// текстуры, переданные через Material::SetTexture, используют свои opts.
struct TextureOptions {
    enum class Filter : uint8_t { Linear, Nearest };
    enum class Wrap   : uint8_t { ClampToEdge, Repeat, MirroredRepeat };
    Filter filter  = Filter::Linear;
    Wrap   wrap    = Wrap::ClampToEdge;
    bool   mipmaps = false;
};

struct ShaderProperty {
    std::string  name;                  // "_MainTex"
    std::string  displayName;           // "Main Texture"
    PropertyType type = PropertyType::Float;

    // Только для Range - границы слайдера.
    float rangeMin = 0.0f;
    float rangeMax = 1.0f;

    PropertyDefault defaultValue;

    // Только для Texture2D. nullopt = engine defaults.
    std::optional<TextureOptions> textureOpts;
};

// -------------------------------------------------------------------------
// Render state - отдельные секции в pass. На runtime собирается в RHI::RenderState.
// Парсим в string'ах чтобы не тащить enum'ы RHI в shaderc.
// -------------------------------------------------------------------------

struct BlendDirective {
    std::string srcColor = "One";       // SrcAlpha / OneMinusSrcAlpha / ...
    std::string dstColor = "Zero";
    std::string opColor  = "Add";
    std::string srcAlpha = "One";
    std::string dstAlpha = "Zero";
    std::string opAlpha  = "Add";
    bool        enabled  = false;       // true если в pass-блоке встретился `blend ...`
    bool        opSpecified = false;    // true если встретился `blendop ...`
};

struct CullDirective {
    std::string mode = "Off";           // Off / Front / Back
};

struct DepthDirective {
    std::optional<bool>        zwrite;          // `zwrite on|off`
    std::optional<std::string> ztest;           // `ztest LessEqual|Equal|...`
};

struct StencilDirective {
    bool                       present = false; // встретился ли `stencil { ... }` блок
    std::optional<int>         reference;
    std::optional<int>         readMask;
    std::optional<int>         writeMask;
    std::optional<std::string> compare;         // CompareOp
    std::optional<std::string> failOp;          // StencilOp
    std::optional<std::string> depthFailOp;
    std::optional<std::string> passOp;
};

struct RenderStateAST {
    BlendDirective   blend;
    CullDirective    cull;
    DepthDirective   depth;
    StencilDirective stencil;
};

// -------------------------------------------------------------------------
// Программа (HLSL внутри hlslprogram { ... })
// -------------------------------------------------------------------------

enum class ShaderLanguage : uint8_t {
    HLSL,    // основной язык
    GLSL,    // legacy/fallback, если когда-то понадобится
};

// multi_compile группа - N keywords. Один из них активен в каждом variant.
// Пустая строка "_" означает «ни один не активен» (Unity convention).
struct VariantGroup {
    std::vector<std::string> keywords;  // ["_", "ALPHA_TEST"]  → 2 варианта
};

struct ShaderProgram {
    ShaderLanguage           language       = ShaderLanguage::HLSL;
    std::string              vertexEntry    = "vert"; // #pragma vertex N
    std::string              fragmentEntry  = "frag"; // #pragma fragment N
    std::vector<VariantGroup> variants;               // #pragma multi_compile lines
    std::string              source;                  // raw текст блока {...} (без обрамляющих скобок)
};

// -------------------------------------------------------------------------
// Pass
// -------------------------------------------------------------------------

struct ShaderPass {
    std::string    name;                // опц.: pass "name" { ... }
    // tags { "LightMode" = "ShadowCaster" } - в порядке файла (LightMode проверен парсером).
    std::vector<std::pair<std::string, std::string>> tags;
    RenderStateAST state;
    ShaderProgram  program;             // hlslprogram { ... }
};

// -------------------------------------------------------------------------
// SubShader
// -------------------------------------------------------------------------

struct SubShader {
    std::unordered_map<std::string, std::string> tags; // tags { "Queue"="Transparent" }
    std::vector<ShaderPass> passes;
};

// -------------------------------------------------------------------------
// Корневая структура: один .shader-файл
// -------------------------------------------------------------------------

struct ShaderAsset {
    std::string                 name;          // shader "Name" { ... }
    std::vector<ShaderProperty> properties;
    std::vector<SubShader>      subShaders;
    std::optional<std::string>  fallback;      // fallback "Other"

    std::string sourcePath;                    // исходный .shader путь (для error reporting)
};

} // namespace Fire2D::Shaderc
