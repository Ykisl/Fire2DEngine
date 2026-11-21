#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Под какую платформу скомпилирован blob. Один pass может нести blob'ы под
// несколько targets - runtime выбирает соответствующий своему IRenderDevice.
// Значения записаны в файле - новые цели только добавляются.
enum class ShaderBinaryTarget : uint8_t {
    Unknown     = 0,
    GLSL_ES_300 = 1,   // текущий бэкенд GLES3 / WebGL2
    GLSL_450    = 2,   // desktop OpenGL 4.5 (если когда-то добавим)
    SPIRV       = 3,   // Vulkan-ready SPIR-V
    MSL         = 4,   // Metal
    HLSL        = 5,   // Direct3D (текст HLSL SM 5.0 от SPIRV-Cross)
    DXIL        = 6,   // Direct3D 12 (байткод DXIL от DXC)
};

} // namespace Fire2D::IO
