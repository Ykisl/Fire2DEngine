#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::Graphics {

// Шейпкей меша (blend shape, morph target): имя + диапазон смещений в общей
// таблице меша (Mesh::GetBlendShapeDeltas). Один кадр - без промежуточных
// форм (in-between).
struct BlendShape {
    std::string name;
    uint32_t    deltaStart = 0;
    uint32_t    deltaCount = 0;
};

} // namespace Fire2D::Graphics
