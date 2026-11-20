#pragma once

#include <string>
#include <string_view>

namespace Fire2D::Shaderc {

// HLSL-префикс шейдера трассировки лучей (.raytrace). Ресурсы движка - в своих
// пространствах регистров, space0 целиком остаётся шейдеру:
//   space1: b0 EngineConstants (u_InvViewProj, u_CameraPos, u_Time, ...),
//           b1 LightConstants (GetLight / SampleAmbient - по ссылке),
//           t0 _RaytracingAccelerationStructure (сцена движка),
//           t1..t3 _RayTracingInstances / _RayTracingGeometries / _RayTracingMaterials,
//           s0 _RayTracingSampler (линейный, повтор);
//   space2: ByteAddressBuffer _RayTracingBuffers[] (вершины / индексы мешей),
//   space3: Texture2D _RayTracingTextures[] (базовые текстуры материалов).
// Хелперы по ссылке: GetHitSurface(attribs) (позиция / нормаль / UV / цвет /
// материал попадания), GenerateCameraRay(pixel, size) (луч камеры).
// Раскладка структур - зеркало Graphics/RayTracing/RayTracingSceneLayout.h.
std::string BuildRayTracingHlslPrefix(std::string_view source);

} // namespace Fire2D::Shaderc
