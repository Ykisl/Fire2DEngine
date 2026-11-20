#pragma once

#include "Fire2D/Shading/RayTracingShaderAsset.h"

#include <expected>
#include <string>

namespace Fire2D::Shaderc {

struct RayTracingCompileError {
    std::string message;   // "file:line: error: ..." или текст DXC
};

// .raytrace (HLSL + прагмы) -> RayTracingShaderAsset (.frt). Прагмы:
//   #pragma max_recursion_depth N          глубина TraceRay (1 - только из raygen)
//   #pragma hitgroup Name closesthit=F anyhit=G
//                                          без них - группа на каждый closesthit
//   #pragma raygeneration A B              порядок raygen (дефолт - порядок в файле)
//   #pragma miss A B                       порядок miss (= MissShaderIndex)
//   #pragma max_payload_size N             байт (дефолт - наибольший payload шейдеров)
//   #pragma max_attribute_size N           байт (дефолт - из шейдеров, минимум 8)
//   #pragma shader_model 6.5               lib_6_5 (RayQuery и т.п.); дефолт 6.3
// Без DXC (не Windows) - ассет без библиотеки + предупреждение в warning.
std::expected<Shading::RayTracingShaderAsset, RayTracingCompileError>
CompileRayTracingShader(const std::string& source, const std::string& path, std::string& warning);

} // namespace Fire2D::Shaderc
