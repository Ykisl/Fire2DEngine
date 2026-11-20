#pragma once

// CPU-скиннинг: шейпкеи и линейное смешивание костей (linear blend skinning).
// Чистые функции без устройства - их зовёт SkinnedMeshRenderer, их же
// проверяют тесты.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/BlendShapeDelta.h"
#include "Fire2D/Graphics/BoneWeight.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Mat4.h"

#include <span>

namespace Fire2D::Graphics {

// vertices[d.vertex] += weight * delta (позиция и нормаль); weight - доля,
// 1 = полная форма (у SkinnedMeshRenderer вес 0..100 делится на 100).
FIRE2D_EXPORT void ApplyBlendShape(std::span<VertexLit> vertices,
                                   std::span<const BlendShapeDelta> deltas, float weight);

// out[i] = sum(w * skin[bone]) * in[i]; нормаль - тем же 3x3, нормированная.
// skin[b] = (мир кости) * bindpose[b] в нужном пространстве. Вершина без
// весов копируется как есть. Индекс кости вне skin - кость пропускается.
// bounds (если не null) - AABB результата. in и out одного размера.
FIRE2D_EXPORT void SkinVertices(std::span<const VertexLit> in, std::span<const BoneWeight> weights,
                                std::span<const Math::Mat4> skin, std::span<VertexLit> out,
                                Math::Bounds* bounds = nullptr);

} // namespace Fire2D::Graphics
