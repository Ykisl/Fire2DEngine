#pragma once

#include "Fire2D/IO/Shader/ShaderTextureOptions.h"
#include "Fire2D/Math/Vec4.h"

#include <cstdint>
#include <optional>
#include <string>

namespace Fire2D::IO {

// Свойство из блока `properties` .shader (Unity Shader properties): Material
// заполняет из него значения по умолчанию.
struct ShaderProperty {
    // Значения записаны в файле.
    enum class Type : uint8_t {
        Float     = 0,
        Range     = 1,
        Color     = 2,
        Vector    = 3,
        Texture2D = 4,
    };
    // Значение по умолчанию - поле по типу.
    struct DefaultValue {
        float       fValue = 0.0f;           // Float / Range
        Math::Vec4  vValue { 0, 0, 0, 0 };   // Color / Vector
        std::string sValue;                  // Texture2D ("white" | "black" | путь)
    };

    std::string  name;
    std::string  displayName;
    Type         type     = Type::Float;
    float        rangeMin = 0.0f;
    float        rangeMax = 1.0f;
    DefaultValue defaultValue;
    std::optional<ShaderTextureOptions> textureOpts;   // Texture2D; nullopt - опции движка
};

} // namespace Fire2D::IO
