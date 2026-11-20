#pragma once

#include "SpirvCompiler.h"   // SpirvStage

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Shaderc {

struct DxilError {
    std::string message;
};

// Есть ли DXC: dxcompiler.dll рядом с Fire2DShaderc.exe (Windows; см.
// external/dxc/README.md). Нет - DXIL-цель не собирается, остальные - как раньше.
bool DxilCompilerAvailable();

// HLSL (после инжекции prefix'а) -> DXIL (Direct3D 12) через DXC. Shader Model 6.0,
// HLSL 2021; контейнер подписан (валидатор встроен в DXC). Входная сигнатура (ISG1)
// остаётся в контейнере - по ней D3D12-бэкенд строит input layout.
//   defines   - keyword'ы variant'а
//   debugName - для текстов ошибок
std::expected<std::vector<uint8_t>, DxilError>
CompileHlslToDxil(std::string_view hlslSource,
                  SpirvStage       stage,
                  std::string_view entryPoint,
                  const std::vector<std::string>& defines,
                  std::string_view debugName);

struct DxilLibraryBlobs {
    std::vector<uint8_t> object;       // DXIL-контейнер библиотеки (с RDAT)
    std::vector<uint8_t> reflection;   // отражение (IDxcUtils::CreateReflection)
};

// HLSL -> DXIL-библиотека (шейдеры трассировки лучей): target "lib_6_3" и выше,
// без точки входа - экспортируются все функции с [shader("...")]. Ресурсы без
// register(...) получают регистры space0 (-auto-binding-space 0).
std::expected<DxilLibraryBlobs, DxilError>
CompileHlslToDxilLibrary(std::string_view hlslSource,
                         std::string_view target,
                         const std::vector<std::string>& defines,
                         std::string_view debugName);

} // namespace Fire2D::Shaderc
