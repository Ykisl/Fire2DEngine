#pragma once

#include "Fire2D/Graphics/Color.h"

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Материал так, как он описан в файле модели (glTF / FBX / OBJ), - до выбора
// шейдера. Цвета - author-значения (sRGB), как у Color по всему движку.
// Graphics::Model::CreateLitMaterial строит по нему SimpleLit.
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
    int32_t     baseColorTexture = -1;          // индекс в ModelData::textures, -1 - нет
};

} // namespace Fire2D::IO
