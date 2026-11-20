#pragma once

#include "Fire2D/RHI/SamplerDesc.h"

#include <cstdint>
#include <span>

namespace Fire2D::RHI {

class IAccelerationStructure;
class IBuffer;
class IRayTracingPipeline;
class ITexture;

enum class RayTracingResourceType : uint8_t {
    Texture,                 // Texture2D
    Buffer,                  // StructuredBuffer (stride > 0) / ByteAddressBuffer
    AccelerationStructure,   // RaytracingAccelerationStructure
};

// Ресурс для чтения шейдером трассировки (регистр t). Тип - как объявлен в
// шейдере: пустой указатель даёт пустой ресурс ЭТОГО типа (чтение - нули,
// пустая сцена - все лучи промахиваются), а не дескриптор чужого вида.
struct RayTracingResource {
    RayTracingResourceType  type    = RayTracingResourceType::Texture;
    ITexture*               texture = nullptr;
    IBuffer*                buffer  = nullptr;
    IAccelerationStructure* accelerationStructure = nullptr;

    static RayTracingResource Texture(ITexture* t) {
        RayTracingResource r; r.type = RayTracingResourceType::Texture; r.texture = t; return r;
    }
    static RayTracingResource Buffer(IBuffer* b) {
        RayTracingResource r; r.type = RayTracingResourceType::Buffer; r.buffer = b; return r;
    }
    static RayTracingResource Scene(IAccelerationStructure* as) {
        RayTracingResource r; r.type = RayTracingResourceType::AccelerationStructure; r.accelerationStructure = as; return r;
    }
};

// Глобальные ресурсы движка (space1..3, см. RayTracingPipelineDesc): сцена
// с данными для хит-шейдеров. Пустые - нули / пустая сцена.
struct RayTracingGlobalBindings {
    IBuffer*                engineConstants = nullptr;   // b0 space1
    IBuffer*                lightConstants  = nullptr;   // b1 space1
    IAccelerationStructure* scene           = nullptr;   // t0 space1 (TLAS)
    IBuffer*                instances       = nullptr;   // t1 space1 (StructuredBuffer)
    IBuffer*                geometries      = nullptr;   // t2 space1
    IBuffer*                materials       = nullptr;   // t3 space1
    std::span<IBuffer* const>  buffers;                  // space2: ByteAddressBuffer[]
    std::span<ITexture* const> textures;                 // space3: Texture2D[]
};

// Запуск лучей: width * height * depth вызовов raygen-шейдера
// (DispatchRaysIndex / DispatchRaysDimensions). Ресурсы space0 - по регистрам
// (индекс в span = номер регистра; недостающие - пустые).
struct RayTracingDispatchDesc {
    IRayTracingPipeline* pipeline      = nullptr;
    uint32_t             rayGeneration = 0;
    uint32_t             width  = 0;
    uint32_t             height = 0;
    uint32_t             depth  = 1;

    std::span<IBuffer* const>            constantBuffers;    // b (uniform-буферы)
    std::span<const RayTracingResource>  shaderResources;    // t
    std::span<ITexture* const>           storageTextures;    // u: RWTexture2D (TextureDesc::randomWrite)
    std::span<const SamplerDesc>         samplers;           // s
    RayTracingGlobalBindings             globals;
};

} // namespace Fire2D::RHI
