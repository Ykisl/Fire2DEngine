#pragma once

// Сцена -> трассировка лучей: MeshRenderer'ы, SkinnedMeshRenderer'ы и свет в
// RayTracingAccelerationStructure (Unity RayTracingAccelerationStructure.AddInstance(renderer)).

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h"

#include <cstdint>

namespace Fire2D {

class MeshRenderer;
class Scene;
class SkinnedMeshRenderer;

// Рендерер как экземпляр: меш, материалы сабмешей (MaterialFor), мировая
// матрица в позе кадра. false - нет меша.
FIRE2D_EXPORT bool AddRayTracingInstance(Graphics::RayTracingAccelerationStructure& structure,
                                         const MeshRenderer& renderer,
                                         const Graphics::RayTracingInstanceSettings& settings = {});

// Скинированный рендерер: меш в позе кадра (SkinnedMesh), BLAS пересобирается
// каждый кадр (вершины меняются). false - нет меша.
FIRE2D_EXPORT bool AddRayTracingInstance(Graphics::RayTracingAccelerationStructure& structure,
                                         const SkinnedMeshRenderer& renderer,
                                         const Graphics::RayTracingInstanceSettings& settings = {});

// Все MeshRenderer'ы и SkinnedMeshRenderer'ы, которые сейчас рисуются (включены, объект активен,
// renderLayer в маске), + свет сцены (Light + renderSettings, ближайшие к
// главной камере). Возвращает число добавленных рендереров.
//   structure.ClearInstances();
//   AddRayTracingInstances(structure, *GetScene());
//   structure.Build();
FIRE2D_EXPORT uint32_t AddRayTracingInstances(Graphics::RayTracingAccelerationStructure& structure, Scene& scene,
                                              uint32_t renderLayerMask = 0xFFFFFFFFu);

} // namespace Fire2D
