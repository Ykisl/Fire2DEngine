#pragma once

#include <cstdint>
#include <cstddef>
#include <string_view>

namespace Fire2D::RHI {

enum class ShaderStage : uint8_t {
    Vertex,
    Fragment,
    Compute,
};

// Формат данных шейдера. RHI не навязывает язык — бэкенды принимают только
// те форматы, которые понимают. Offline shader compiler пакует исходник
// в нужные варианты (GLSL для WebGL/GLES3, SPIR-V для Vulkan, SHBIN для 3DS
// и т.п.), а ассет-система выбирает вариант под текущее устройство.
enum class ShaderFormat : uint8_t {
    Unknown = 0,
    GLSL_ES_300,   // текст, OpenGL ES 3.0 / WebGL2
    GLSL_450,      // текст, desktop OpenGL 4.5
    SPIRV,         // бинарный SPIR-V (Vulkan)
    DXBC,          // бинарный D3D11
    DXIL,          // бинарный D3D12
    MSL,           // текст, Metal Shading Language
    MSL_AIR,       // бинарный Metal
    PICA_SHBIN,    // бинарный Nintendo 3DS (picasso)
    NVN,           // бинарный Nintendo Switch
};

struct ShaderDesc {
    ShaderStage      stage  = ShaderStage::Vertex;
    ShaderFormat     format = ShaderFormat::Unknown;
    const void*      data   = nullptr;
    size_t           size   = 0; // байты
    std::string_view entryPoint = "main";
    std::string_view debugName  = {};
};

} // namespace Fire2D::RHI
