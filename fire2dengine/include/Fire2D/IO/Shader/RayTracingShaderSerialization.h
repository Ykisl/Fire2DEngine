#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Shader/RayTracingShaderData.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Запечённый шейдер трассировки (.frt) <-> IO::RayTracingShaderData. Единственное
// место, которое знает раскладку файла: движок читает, Fire2DShaderc пишет
// (реализация - src/IO/Shader/RayTracingShaderSerialization.cpp, собирается и в
// движок, и в тул).
//
// Раскладка (little-endian, без выравнивания; Str - u32 длина + байты):
//   Magic "F2DRTSHD" (8), Version u32
//   Name
//   MaxPayloadSize u32, MaxAttributeSize u32, MaxRecursionDepth u32
//   RayGeneration: u32 count + Str;  Miss: u32 count + Str
//   HitGroups: u32 count + { Name, ClosestHit, AnyHit }
//   Bindings:  u32 count + { Name, Kind u8, Slot u32, Size u32 }
//   Constants: u32 count + { Name, Buffer u32 (регистр b), Offset u32, Size u32,
//                            BaseType u8, Rows u8, Columns u8, Elements u32, RowMajor u8 }
//   Library: u32 size + байты
//   SourcePath, Dependencies: u32 count + Str (hot-reload, как .fgs)

namespace Fire2D::IO {

inline constexpr char     kRayTracingShaderMagic[8] = { 'F','2','D','R','T','S','H','D' };
inline constexpr uint32_t kRayTracingShaderVersion  = 1;

// Байты начинаются с магии запечённого шейдера трассировки.
inline bool IsSerializedRayTracingShader(const void* data, std::size_t size) {
    return data && size >= 8 && std::memcmp(data, kRayTracingShaderMagic, 8) == 0;
}

// false - не .frt / другая версия / обрезан / неизвестный код (причина в error).
FIRE2D_EXPORT bool ReadRayTracingShaderData(const void* data, std::size_t size, RayTracingShaderData& out,
                                            std::string* error = nullptr);

FIRE2D_EXPORT std::vector<uint8_t> WriteRayTracingShaderData(const RayTracingShaderData& data);

} // namespace Fire2D::IO
