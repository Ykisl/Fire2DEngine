#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace Fire2D::Graphics {

// В каком проходе движка рисуется pass шейдера - тег pass'а LightMode (Unity URP
// `Tags { "LightMode" = "..." }`):
//
//   pass {
//       tags { "LightMode" = "ShadowCaster" }
//       ...
//   }
//
// Без тега - Forward. Свой ShadowCaster / DepthNormals у шейдера рисует тень и
// глубину-нормали (экранный AO) так, как шейдер рисует объект (сдвиг вершин,
// свой вырез); нет такого pass'а - движок берёт встроенный.
enum class ShaderLightMode : uint8_t {
    Forward,        // обычная отрисовка объекта (все такие pass'ы - по порядку)
    ShadowCaster,   // карта теней (Render::ShadowPass)
    DepthNormals,   // глубина и нормали камеры (Render::DepthNormalsPass, экранный AO)
};

inline constexpr std::string_view ShaderLightModeName(ShaderLightMode mode) {
    switch (mode) {
        case ShaderLightMode::Forward:      return "Forward";
        case ShaderLightMode::ShadowCaster: return "ShadowCaster";
        case ShaderLightMode::DepthNormals: return "DepthNormals";
    }
    return "Forward";
}

// Значение тега LightMode; неизвестное - nullopt.
inline constexpr std::optional<ShaderLightMode> ParseShaderLightMode(std::string_view name) {
    for (ShaderLightMode m : { ShaderLightMode::Forward, ShaderLightMode::ShadowCaster,
                               ShaderLightMode::DepthNormals })
        if (ShaderLightModeName(m) == name) return m;
    return std::nullopt;
}

} // namespace Fire2D::Graphics
