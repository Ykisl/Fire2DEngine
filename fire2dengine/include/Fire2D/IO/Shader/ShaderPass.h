#pragma once

#include "Fire2D/IO/Shader/ShaderRenderState.h"
#include "Fire2D/IO/Shader/ShaderSamplerBinding.h"
#include "Fire2D/IO/Shader/ShaderUboField.h"
#include "Fire2D/IO/Shader/ShaderVariant.h"
#include "Fire2D/RHI/VertexTypes.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Fire2D::IO {

// Pass шейдера: фиксированные стадии, отражение (поля MaterialConstants,
// текстуры, вершинный вход) и скомпилированные варианты.
struct ShaderPass {
    std::string                       name;
    // Теги pass'а (`tags { "LightMode" = "ShadowCaster" }`) в порядке файла.
    // LightMode решает, в каком проходе движка pass рисуется (Graphics::ShaderLightMode).
    std::vector<std::pair<std::string, std::string>> tags;
    ShaderRenderState                 state;
    uint32_t                          materialUboSize = 0;
    std::vector<ShaderUboField>       materialFields;
    std::vector<ShaderSamplerBinding> samplers;
    // Вершинный вход из отражения VS (location + формат + смещение + stride).
    // Runtime берёт его для конвейера, если вызывающий не передал свой.
    RHI::VertexLayout                 vertexLayout;

    // Keyword -> бит: индекс в массиве - позиция бита в keywordMask Material'а.
    // Пусто - только базовый вариант.
    std::vector<std::string>          keywords;
    std::vector<ShaderVariant>        variants;

    // Значение тега; nullptr - тега нет.
    const std::string* FindTag(std::string_view key) const {
        for (const auto& [k, v] : tags)
            if (k == key) return &v;
        return nullptr;
    }
};

} // namespace Fire2D::IO
