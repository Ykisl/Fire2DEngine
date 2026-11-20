#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Fire2D::RHI {

// Hit-группа: что вызывается при попадании луча в треугольник. Пустое имя
// шейдера - его нет (группа только с any-hit - тени по альфа-тесту).
struct RayTracingHitGroupDesc {
    std::string_view name;          // имя группы в таблице (экспорт state object'а)
    std::string_view closestHit;    // экспорт библиотеки: [shader("closesthit")]
    std::string_view anyHit;        // [shader("anyhit")]
};

// Конвейер трассировки: DXIL-библиотека (Fire2DShaderc, .raytrace -> .frt) +
// таблица шейдеров. Индексы в DispatchRays / TraceRay:
//   rayGeneration[i] - RayTracingDispatchDesc::rayGeneration = i;
//   miss[i]          - MissShaderIndex у TraceRay;
//   hitGroups[i]     - запись таблицы hit-групп: RayContributionToHitGroupIndex
//                      + MultiplierForGeometryContributionToHitGroupIndex * GeometryIndex()
//                      + RayTracingInstance::hitGroupIndex.
//
// Ресурсы шейдеров: глобальная корневая сигнатура (локальных аргументов нет).
//   space0 - ресурсы библиотеки по регистрам из отражения: b0..b(n-1) (cbuffer),
//            t0.. (текстуры, буферы, ускоряющие структуры), u0.. (RWTexture2D), s0..;
//   space1 - глобальные ресурсы движка: b0 EngineConstants, b1 LightConstants,
//            t0 ускоряющая структура сцены, t1..t3 буферы данных сцены,
//            s0 - линейный сэмплер с повтором;
//   space2 - ByteAddressBuffer[] без границ, space3 - Texture2D[] без границ.
struct RayTracingPipelineDesc {
    const void* library     = nullptr;   // DXIL-библиотека (lib_6_3+)
    std::size_t librarySize = 0;

    std::span<const std::string_view>       rayGeneration;
    std::span<const std::string_view>       miss;
    std::span<const RayTracingHitGroupDesc> hitGroups;

    uint32_t maxPayloadSize    = 16;   // байт, наибольший payload TraceRay
    uint32_t maxAttributeSize  = 8;    // байт, BuiltInTriangleIntersectionAttributes = 8
    uint32_t maxRecursionDepth = 1;    // 1 - TraceRay только из raygen

    // Число регистров space0 каждого вида (наибольший регистр + 1).
    uint32_t constantBuffers  = 0;     // b
    uint32_t shaderResources  = 0;     // t
    uint32_t storageResources = 0;     // u
    uint32_t samplers         = 0;     // s

    std::string_view debugName;
};

// Лимиты регистров space0 (корневая сигнатура не больше 64 DWORD).
inline constexpr uint32_t kMaxRayTracingConstantBuffers  = 8;
inline constexpr uint32_t kMaxRayTracingShaderResources  = 16;
inline constexpr uint32_t kMaxRayTracingStorageResources = 8;
inline constexpr uint32_t kMaxRayTracingSamplers         = 16;

} // namespace Fire2D::RHI
