#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Shaderc {

enum class SpirvStage : uint8_t { Vertex, Fragment };

struct SpirvError {
    std::string message;
};

struct SpirvBlob {
    std::vector<uint32_t> code;  // SPIR-V - массив 32-битных слов
};

// Компилирует HLSL → SPIR-V через glslang.
//   hlslSource - полный HLSL после инжекции prefix'а
//   entryPoint - имя функции (vert / frag из #pragma)
//   defines    - список keyword'ов variant'а (например {"ALPHA_TEST"})
//   debugName  - для текстов ошибок
std::expected<SpirvBlob, SpirvError>
CompileHlslToSpirv(std::string_view hlslSource,
                   SpirvStage       stage,
                   std::string_view entryPoint,
                   const std::vector<std::string>& defines,
                   std::string_view debugName);

// Однократно при старте процесса. Внутри: glslang::InitializeProcess().
void InitGlslang();
void FinalizeGlslang();

} // namespace Fire2D::Shaderc
