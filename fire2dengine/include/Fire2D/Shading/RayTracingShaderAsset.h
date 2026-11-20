#pragma once

// =========================================================================
// Шейдер трассировки лучей: .raytrace (HLSL) -> Fire2DShaderc -> .frt.
//
// .frt - DXIL-библиотека (raygen / miss / closest-hit / any-hit) + таблица
// шейдеров + отражение ресурсов space0 (имя -> регистр) и полей cbuffer'ов,
// чтобы движок привязывал всё по имени (Unity RayTracingShader.SetTexture /
// SetFloat / SetAccelerationStructure).
//
// Layout (little-endian, без выравнивания; строки - u32 длина + байты):
//   Magic "F2DRTSHD" (8), Version u32
//   Name
//   MaxPayloadSize u32, MaxAttributeSize u32, MaxRecursionDepth u32
//   RayGeneration: u32 count + строки;  Miss: u32 count + строки
//   HitGroups: u32 count + { Name, ClosestHit, AnyHit }
//   Bindings:  u32 count + { Name, Kind u8, Slot u32, Size u32 }
//   Constants: u32 count + { Name, Buffer u32 (регистр b), Offset u32, Size u32,
//                            BaseType u8, Rows u8, Columns u8, Elements u32, RowMajor u8 }
//   Library: u32 size + байты (пусто - собрано без DXC, трассировки не будет)
//   SourcePath, Dependencies: u32 count + строки (hot-reload, как .fgs)
//
// Сериализация и разбор - здесь же (src/Shading/RayTracingShaderAsset.cpp),
// общие для Fire2DShaderc и движка.
// =========================================================================

#include "Fire2D/Fire2DExport.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Fire2D::Shading {

inline constexpr char     kRayTracingShaderMagic[8] = { 'F','2','D','R','T','S','H','D' };
inline constexpr uint32_t kRayTracingShaderVersion  = 1;

// Вид ресурса space0 (регистр по виду: b / t / u / s).
enum class RayTracingBindingKind : uint8_t {
    ConstantBuffer        = 0,   // b: cbuffer (в т.ч. $Globals - глобальные переменные)
    Texture               = 1,   // t: Texture2D
    Buffer                = 2,   // t: StructuredBuffer / ByteAddressBuffer
    AccelerationStructure = 3,   // t: RaytracingAccelerationStructure
    StorageTexture        = 4,   // u: RWTexture2D
    Sampler               = 5,   // s: SamplerState
};

struct RayTracingBinding {
    std::string           name;
    RayTracingBindingKind kind = RayTracingBindingKind::Texture;
    uint32_t              slot = 0;   // номер регистра
    uint32_t              size = 0;   // ConstantBuffer: байт
};

enum class RayTracingConstantBaseType : uint8_t { Float = 0, Int = 1, UInt = 2, Bool = 3 };

// Поле cbuffer'а space0 (глобальные переменные шейдера - в $Globals).
struct RayTracingConstant {
    std::string                name;
    uint32_t                   buffer   = 0;   // регистр b cbuffer'а
    uint32_t                   offset   = 0;   // байт от начала cbuffer'а
    uint32_t                   size     = 0;
    RayTracingConstantBaseType baseType = RayTracingConstantBaseType::Float;
    uint8_t                    rows     = 1;   // 1 - скаляр/вектор; матрица - строк
    uint8_t                    columns  = 1;
    uint32_t                   elements = 0;   // массив: число элементов, 0 - не массив
    bool                       rowMajor = false;
};

struct RayTracingHitGroup {
    std::string name;
    std::string closestHit;
    std::string anyHit;
};

struct RayTracingShaderAsset {
    std::string name;
    uint32_t    maxPayloadSize    = 32;
    uint32_t    maxAttributeSize  = 8;
    uint32_t    maxRecursionDepth = 1;

    std::vector<std::string>        rayGeneration;   // индекс = RayTracingDispatchDesc::rayGeneration
    std::vector<std::string>        miss;            // индекс = MissShaderIndex у TraceRay
    std::vector<RayTracingHitGroup> hitGroups;       // индекс = запись таблицы hit-групп

    std::vector<RayTracingBinding>  bindings;        // ресурсы space0
    std::vector<RayTracingConstant> constants;       // поля cbuffer'ов space0

    std::vector<uint8_t>     library;                // DXIL (lib_6_3+)
    std::string              sourcePath;
    std::vector<std::string> dependencies;           // .hlsli
};

FIRE2D_EXPORT std::vector<uint8_t> SerializeRayTracingShader(const RayTracingShaderAsset& asset);
// nullopt - не .frt / другая версия / обрезан.
FIRE2D_EXPORT std::optional<RayTracingShaderAsset> ParseRayTracingShader(const uint8_t* data, std::size_t size);

} // namespace Fire2D::Shading
