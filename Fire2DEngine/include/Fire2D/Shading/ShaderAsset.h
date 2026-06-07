#pragma once

// =========================================================================
// Runtime-представление распарсенного .shader.bin. Это плоские POD-структуры,
// поверх которых строятся Graphics::Shader и Material.
//
// Сериализация — в Tools/Fire2DShaderc/src/BinaryPackager.cpp.
// Десериализация — в Fire2D/Shading/ShaderBinaryReader.cpp.
// Формат — в Fire2D/Shading/ShaderBinary.h.
// =========================================================================

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/RHI/RenderState.h"
#include "Fire2D/RHI/VertexTypes.h"
#include "Fire2D/Shading/ShaderBinary.h"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Fire2D::Shading {

using Math::Vec4;

// Default-значение property — разные представления для разных типов.
struct PropertyDefault {
    float       fValue = 0.0f;           // для Float/Range
    Vec4        vValue { 0, 0, 0, 0 };   // для Color/Vector
    std::string sValue;                  // для Texture2D ("white" | "black" | путь)
};

// Опции загрузки для Texture2D-default. nullopt в ShaderProperty = engine defaults.
struct TextureLoadOptions {
    SerializedTextureFilter filter  = SerializedTextureFilter::Linear;
    SerializedTextureWrap   wrap    = SerializedTextureWrap::ClampToEdge;
    bool                    mipmaps = false;
};

struct ShaderProperty {
    std::string             name;
    std::string             displayName;
    SerializedPropertyType  type;
    float                   rangeMin = 0.0f;
    float                   rangeMax = 1.0f;
    PropertyDefault         defaultValue;
    std::optional<TextureLoadOptions> textureOpts;
};

// Поле внутри MaterialConstants UBO — runtime пишет значения в правильный
// offset, опираясь на эту таблицу.
struct UboField {
    std::string             name;
    SerializedUboFieldType  type;
    uint32_t                offset;
    uint32_t                size;
};

struct SamplerBinding {
    std::string name;
    uint32_t    unit;        // тот же, что binding в шейдере
};

struct CompiledBlobs {
    ShaderBinaryTarget          target = ShaderBinaryTarget::Unknown;
    std::vector<uint8_t>        vertex;
    std::vector<uint8_t>        fragment;
};

struct ShaderVariant {
    uint64_t                    keywordMask = 0;
    std::vector<CompiledBlobs>  blobsPerTarget;
};

struct ShaderPass {
    std::string                 name;
    RHI::RenderState            state;            // полностью замапленный
    uint32_t                    materialUboSize = 0;
    std::vector<UboField>       materialFields;
    std::vector<SamplerBinding> samplers;
    // Auto-reflected vertex input layout (location + format + offset + stride).
    // Runtime использует его при создании pipeline'а, если пользователь не
    // передал override.
    RHI::VertexLayout           vertexLayout;

    // Keyword → bit mapping. Index в этом массиве — bit position в
    // keywordMask у Material'а. Длина 0 = только baseline вариант.
    std::vector<std::string>    keywords;
    std::vector<ShaderVariant>  variants;
};

struct SubShader {
    std::unordered_map<std::string, std::string> tags;
    std::vector<ShaderPass>                       passes;
};

struct ShaderAsset {
    std::string                  name;
    std::vector<ShaderProperty>  properties;
    std::vector<SubShader>       subShaders;
    std::optional<std::string>   fallback;

    // Hot-reload metadata (v7). Абсолютный путь к source .shader на
    // build-машине и список .hlsli зависимостей. На target machine эти
    // файлы могут отсутствовать — hot-reload silently no-op.
    std::string                  sourcePath;
    std::vector<std::string>     hotReloadDeps;
};

// Парсит .shader.bin байты в ShaderAsset. Возвращает nullopt при ошибке;
// детали — в лог через FIRE2D_ERROR.
FIRE2D_EXPORT std::optional<ShaderAsset>
ParseShaderBinary(const uint8_t* data, size_t size);

// Удобство: загрузить файл и распарсить.
FIRE2D_EXPORT std::optional<ShaderAsset>
LoadShaderBinaryFile(const std::string& path);

} // namespace Fire2D::Shading
