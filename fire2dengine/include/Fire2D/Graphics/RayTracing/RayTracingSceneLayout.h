#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Записи данных сцены трассировки (StructuredBuffer'ы space1) - зеркало
// структур, которые Fire2DShaderc инжектит в .raytrace
// (tools/Fire2DShaderc/src/RayTracingInjector.cpp). Меняешь одно - меняй и другое.
//
// Экземпляр TLAS = сабмеш рендерера: InstanceIndex() в хит-шейдере - индекс
// RayTracingInstanceData (без GeometryIndex() - работает и на DXR 1.0).

struct RayTracingInstanceData {
    uint32_t geometry = 0;   // запись RayTracingGeometryData
    uint32_t material = 0;   // запись RayTracingMaterialData
    uint32_t subMesh  = 0;
    uint32_t flags    = 0;
};
static_assert(sizeof(RayTracingInstanceData) == 16, "RayTracingInstanceData: 16 bytes (HLSL stride)");

inline constexpr uint32_t kRayTracingNoIndexBuffer        = 0xFFFFFFFFu;
inline constexpr uint32_t kRayTracingGeometry16BitIndices = 1u;

struct RayTracingGeometryData {
    uint32_t vertexBuffer = 0;                          // индекс в _RayTracingBuffers
    uint32_t indexBuffer  = kRayTracingNoIndexBuffer;
    uint32_t firstIndex   = 0;
    uint32_t flags        = 0;                          // kRayTracingGeometry16BitIndices
    uint32_t vertexStride = 0;
    int32_t  normalOffset = -1;                         // байт от начала вершины, -1 - нет
    int32_t  uvOffset     = -1;
    int32_t  colorOffset  = -1;
};
static_assert(sizeof(RayTracingGeometryData) == 32, "RayTracingGeometryData: 32 bytes (HLSL stride)");

struct RayTracingMaterialData {
    float    baseColor[4] = { 1, 1, 1, 1 };   // render-space
    float    emission[4]  = { 0, 0, 0, 0 };
    float    metallic     = 0.0f;
    float    smoothness   = 0.5f;
    float    specular     = 0.5f;
    int32_t  baseMap      = -1;               // индекс в _RayTracingTextures, -1 - нет
    float    alphaCutoff  = -1.0f;            // < 0 - без альфа-теста
    uint32_t flags        = 0;
    float    pad[2]       = { 0, 0 };
};
static_assert(sizeof(RayTracingMaterialData) == 64, "RayTracingMaterialData: 64 bytes (HLSL stride)");

} // namespace Fire2D::Graphics
