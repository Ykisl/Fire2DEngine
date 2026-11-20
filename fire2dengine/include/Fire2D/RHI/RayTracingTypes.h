#pragma once

// Трассировка лучей (DXR в D3D12; задел под Vulkan Ray Tracing): описание
// геометрии ускоряющих структур и экземпляров сцены. Есть ли трассировка -
// IRenderDevice::IsFeatureSupported(DeviceFeature::RayTracing / RayQuery).
//
// Модель (как в DXR/Vulkan):
//   BLAS (bottom level) - треугольники одного меша (по геометрии на сабмеш);
//   TLAS (top level)    - экземпляры BLAS с трансформами: сцена для TraceRay.

#include "Fire2D/RHI/BufferTypes.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace Fire2D::RHI {

class IAccelerationStructure;
class IBuffer;

// Флаги построения ускоряющей структуры (битовая маска).
enum AccelerationStructureBuildFlags : uint32_t {
    AccelerationStructureBuild_None            = 0,
    AccelerationStructureBuild_PreferFastTrace = 1u << 0,   // дефолт движка: статичная геометрия
    AccelerationStructureBuild_PreferFastBuild = 1u << 1,   // пересобирается каждый кадр
    AccelerationStructureBuild_AllowUpdate     = 1u << 2,   // TLAS: быстрое обновление трансформов
    AccelerationStructureBuild_MinimizeMemory  = 1u << 3,
};

// Геометрия BLAS: треугольники. Позиция вершины - float3 в начале каждой
// вершины (vertexOffset + i * vertexStride), как у Vertex / VertexLit движка.
struct RayTracingGeometryDesc {
    IBuffer*    vertexBuffer = nullptr;
    uint64_t    vertexOffset = 0;        // байт от начала буфера
    uint32_t    vertexStride = 0;
    uint32_t    vertexCount  = 0;
    IBuffer*    indexBuffer  = nullptr;  // nullptr - треугольники подряд (3 вершины на штуку)
    IndexFormat indexFormat  = IndexFormat::UInt32;
    uint32_t    firstIndex   = 0;
    uint32_t    indexCount   = 0;
    // true - any-hit шейдеры не вызываются (быстрее); false - вызываются
    // (альфа-тест листвы, полупрозрачные тени).
    bool        opaque       = true;
};

struct BottomLevelASDesc {
    std::span<const RayTracingGeometryDesc> geometries;   // GeometryIndex() в hit-шейдере = индекс здесь
    uint32_t         flags = AccelerationStructureBuild_PreferFastTrace;
    std::string_view debugName;
};

// Флаги экземпляра (D3D12_RAYTRACING_INSTANCE_FLAGS).
enum RayTracingInstanceFlags : uint8_t {
    RayTracingInstance_None                      = 0,
    RayTracingInstance_TriangleCullDisable       = 1u << 0,   // не отсекать грани лучом с CULL_*_FACING
    RayTracingInstance_FrontCounterClockwise     = 1u << 1,   // лицевая сторона - обход против часовой
    RayTracingInstance_ForceOpaque               = 1u << 2,
    RayTracingInstance_ForceNonOpaque            = 1u << 3,
};

// Экземпляр сцены TLAS: BLAS + мировая матрица 3x4 (строки; столбец 3 -
// перенос) + идентификаторы для шейдеров.
struct RayTracingInstance {
    float    transform[3][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
    uint32_t instanceID     = 0;      // 24 бита: InstanceID() в шейдере
    uint8_t  mask           = 0xFF;   // InstanceInclusionMask у TraceRay
    uint32_t hitGroupIndex  = 0;      // 24 бита: смещение записи в таблице hit-групп
    uint8_t  flags          = RayTracingInstance_None;
    IAccelerationStructure* bottomLevel = nullptr;
};

struct TopLevelASDesc {
    uint32_t         maxInstances = 64;  // ёмкость; Build с большим числом пересоздаёт буферы
    uint32_t         flags = AccelerationStructureBuild_PreferFastTrace;
    std::string_view debugName;
};

} // namespace Fire2D::RHI
