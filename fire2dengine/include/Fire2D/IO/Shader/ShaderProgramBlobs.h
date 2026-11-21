#pragma once

#include "Fire2D/IO/Shader/ShaderBinaryTarget.h"

#include <cstdint>
#include <vector>

namespace Fire2D::IO {

// Скомпилированная пара стадий под одну цель: текст (GLSL / MSL / HLSL) или
// байткод (SPIR-V / DXIL).
struct ShaderProgramBlobs {
    ShaderBinaryTarget   target = ShaderBinaryTarget::Unknown;
    std::vector<uint8_t> vertex;
    std::vector<uint8_t> fragment;
};

} // namespace Fire2D::IO
