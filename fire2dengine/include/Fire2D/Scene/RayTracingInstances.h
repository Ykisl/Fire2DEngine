#pragma once

// Сцена -> трассировка лучей: MeshRenderer'ы и свет в RayTracingAccelerationStructure
// (Unity RayTracingAccelerationStructure.AddInstance(renderer)).

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h"

#include <cstdint>

namespace Fire2D {

class MeshRenderer;
class Scene;

// Рендерер как экземпляр: меш, материалы сабмешей (MaterialFor), мировая
// матрица в позе кадра. false - нет меша.
FIRE2D_EXPORT bool AddRayTracingInstance(Graphics::RayTracingAccelerationStructure& structure,
                                         const MeshRenderer& renderer,
                                         const Graphics::RayTracingInstanceSettings& settings = {});

// Все MeshRenderer'ы, которые сейчас рисуются (включены, объект активен,
// renderLayer в маске), + свет сцены (Light + renderSettings, ближайшие к
// главной камере). Возвращает число добавленных рендереров.
//   structure.ClearInstances();
//   AddRayTracingInstances(structure, *GetScene());
//   structure.Build();
FIRE2D_EXPORT uint32_t AddRayTracingInstances(Graphics::RayTracingAccelerationStructure& structure, Scene& scene,
                                              uint32_t renderLayerMask = 0xFFFFFFFFu);

} // namespace Fire2D
