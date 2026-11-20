#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Shaderc {

// Сгенерировать C++ source с массивом байт + объявлениями. Файл компилится
// в любую статическую/динамическую библиотеку, шейдер становится встроенным
// в .lib/.dll. Имя символа выводится из shader name (sym = MakeSymbolName).
//
//   Sprite          → kShader_Sprite        / kShader_Sprite_Size
//   Sprite/Default  → kShader_Sprite_Default / ...
//
// Прямого .h-файла не генерим - потребители делают extern decl сами, чтобы
// не плодить генерируемые хедеры.
// prefix - начало имени символа: "kShader_" (.fgs), "kRayTracingShader_" (.frt).
std::string EmitCppByteArray(std::string_view shaderName,
                             const std::vector<uint8_t>& binBytes,
                             std::string_view prefix = "kShader_");

// Преобразует `Sprite/Default` → `Sprite_Default`. Любой не-alpha/digit/_
// символ → `_`. Используется в имени C-символа и снаружи (CMake).
std::string MakeSymbolName(std::string_view shaderName);

} // namespace Fire2D::Shaderc
