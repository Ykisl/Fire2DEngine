#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Диапазон индексов, рисуемый своим материалом (Unity SubMeshDescriptor).
// MeshRenderer рисует сабмеш i материалом materials[i].
struct SubMesh {
    uint32_t indexStart = 0;
    uint32_t indexCount = 0;
};

} // namespace Fire2D::Graphics
