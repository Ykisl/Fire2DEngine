#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Веса вершины скинированного меша (Unity BoneWeight): до 4 костей по
// убыванию веса, сумма 1. Индекс кости - в Mesh::GetBindposes() и в
// SkinnedMeshRenderer::bones. Все веса 0 - вершина не привязана к костям.
struct BoneWeight {
    uint16_t boneIndex[4] = { 0, 0, 0, 0 };
    float    weight[4]    = { 0.0f, 0.0f, 0.0f, 0.0f };
};

} // namespace Fire2D::Graphics
