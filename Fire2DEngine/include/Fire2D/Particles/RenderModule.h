#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D::Graphics { class Texture; }

namespace Fire2D::Particles {

enum class ParticleBlendMode : uint8_t {
    Alpha    = 0,
    Additive = 1,
};

// RenderModule - какие текстуры использовать + blend mode. Каждая частица
// держит spriteIndex в textures[]; выбирается рандомно на spawn'е если
// randomSprite=true. Для одной текстуры - просто textures.push_back(tex).
struct RenderModule {
    std::vector<std::shared_ptr<Graphics::Texture>> textures;
    bool              randomSprite = true;
    ParticleBlendMode blend        = ParticleBlendMode::Alpha;
};

} // namespace Fire2D::Particles
