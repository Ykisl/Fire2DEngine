#pragma once

#include "Fire2D/Graphics/Color.h"

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Материал так, как он описан в файле модели (glTF / FBX / OBJ), - до выбора
// шейдера. Цвета - author-значения (sRGB), как у Color по всему движку.
// Graphics::Model::CreateMaterial строит по нему встроенный Lit (physicallyBased)
// или SimpleLit.
struct ModelMaterial {
    enum class AlphaMode : uint8_t {
        Opaque = 0,
        Mask   = 1,   // alpha-test по alphaCutoff (листва, решётки)
        Blend  = 2,   // полупрозрачный (SimpleLit v1 рисует как Opaque)
    };

    std::string name;
    Color       baseColor   = Color::White();
    Color       emission    = Color::Black();   // rgb, допускает > 1 (HDR)
    float       smoothness  = 0.5f;             // 0..1 (glTF: 1 - roughness)
    float       metallic    = 0.0f;
    float       specular    = 0.5f;             // 0.5 = F0 4% (Blender), 0 = матовый
    float       alphaCutoff = 0.5f;
    AlphaMode   alphaMode   = AlphaMode::Opaque;
    bool        doubleSided = false;
    // Материал описан физически (glTF metallic-roughness, PBR-материал FBX) - Lit;
    // иначе (Phong / Lambert FBX и OBJ) - SimpleLit.
    bool        physicallyBased = false;

    // Текстуры - индексы в ModelData::textures, -1 - нет. Раскладка каналов - glTF.
    int32_t     baseColorTexture         = -1;  // rgb + alpha, sRGB
    int32_t     metallicRoughnessTexture = -1;  // G - roughness, B - metallic (ORM - как есть), linear
    int32_t     occlusionTexture         = -1;  // R - затенение окружения, linear
    float       occlusionStrength        = 1.0f;   // 0 - карта не действует, 1 - полностью
    int32_t     emissionTexture          = -1;  // rgb, sRGB; умножается на emission
    int32_t     normalTexture            = -1;  // карта нормалей пространства касательных
                                                // (+Y - вверх по картинке, glTF / OpenGL), linear
    float       normalScale              = 1.0f;   // сила наклона (glTF normalTexture.scale)
};

} // namespace Fire2D::IO
