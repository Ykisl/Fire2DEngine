#pragma once

#include "DxilCompiler.h"   // DxilError

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {

// Вид функции DXIL-библиотеки (DXIL::ShaderKind / D3D12_SHVER_*).
enum class DxilShaderKind : uint32_t {
    Library       = 6,    // обычная экспортируемая функция
    RayGeneration = 7,
    Intersection  = 8,
    AnyHit        = 9,
    ClosestHit    = 10,
    Miss          = 11,
    Callable      = 12,
};

struct DxilFunction {
    std::string    name;            // без декорирования (имя экспорта)
    DxilShaderKind kind = DxilShaderKind::Library;
};

// Ресурс (D3D12_SHADER_INPUT_BIND_DESC): type - D3D_SHADER_INPUT_TYPE.
struct DxilResource {
    std::string name;
    uint32_t    type      = 0;
    uint32_t    dimension = 0;   // D3D_SRV_DIMENSION
    uint32_t    bindPoint = 0;
    uint32_t    bindCount = 1;   // 0 - массив без границ
    uint32_t    space     = 0;
};

enum class DxilBaseType : uint8_t { Float, Int, UInt, Bool, Other };

struct DxilVariable {
    std::string  name;           // поле структуры - "s.field"
    uint32_t     offset   = 0;
    uint32_t     size     = 0;
    DxilBaseType baseType = DxilBaseType::Float;
    uint32_t     rows     = 1;
    uint32_t     columns  = 1;
    uint32_t     elements = 0;
    bool         rowMajor = false;
};

struct DxilConstantBuffer {
    std::string               name;   // "$Globals" - глобальные переменные
    uint32_t                  size = 0;
    std::vector<DxilVariable> variables;
};

struct DxilLibraryInfo {
    std::vector<DxilFunction>       functions;
    std::vector<DxilResource>       resources;         // объединение по всем функциям (по имени)
    std::vector<DxilConstantBuffer> constantBuffers;
};

// Отражение DXIL-библиотеки (блоб DXC_OUT_REFLECTION).
std::expected<DxilLibraryInfo, DxilError> ReflectDxilLibrary(const std::vector<uint8_t>& reflection);

// Размеры payload / атрибутов ray tracing-функций из RDAT контейнера
// библиотеки (рантайм-данные, которые читает и D3D12). Пусто - нет RDAT.
struct DxilRayTracingSizes {
    std::string    name;
    DxilShaderKind kind = DxilShaderKind::Library;
    uint32_t       payloadSize   = 0;
    uint32_t       attributeSize = 0;
};
std::vector<DxilRayTracingSizes> ReadDxilRayTracingSizes(const std::vector<uint8_t>& container);

// "\x01?Raygen@@YAXXZ" -> "Raygen"; недекорированное - как есть.
std::string UndecorateDxilName(const std::string& name);

} // namespace Fire2D::Shaderc
