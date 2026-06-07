#pragma once

#include "ShaderAST.h"
#include <expected>
#include <string>
#include <string_view>

namespace Fire2D::Shaderc {

// Ошибка парсинга — позиция в исходнике + сообщение.
struct ParseError {
    std::string message;
    uint32_t    line   = 0;
    uint32_t    column = 0;
};

// Парсит текст .shader-файла в AST. sourcePath используется только для
// заполнения ShaderAsset::sourcePath и в текстах ошибок.
std::expected<ShaderAsset, ParseError>
ParseShader(std::string_view source, std::string_view sourcePath);

} // namespace Fire2D::Shaderc
