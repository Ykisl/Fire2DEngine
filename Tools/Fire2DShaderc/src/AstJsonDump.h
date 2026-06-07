#pragma once

#include "ShaderAST.h"
#include <string>

namespace Fire2D::Shaderc {

// Сериализация AST в JSON (для дебага парсера и golden-тестов).
// Минимальный кастомный сериализатор — без зависимостей.
std::string DumpAstJson(const ShaderAsset& asset);

} // namespace Fire2D::Shaderc
