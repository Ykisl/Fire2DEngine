#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Shaderc {

struct PreprocessError { std::string message; };

struct PreprocessResult {
    std::string              source;        // развёрнутый HLSL без include-директив
    std::vector<std::string> includedFiles; // абсолютные пути всех включённых .hlsli
};

// Развернуть `#include "name.hlsli"` директивы в source. Имена резолвятся
// относительно `ownerPath` (директория, в которой лежит .shader-файл).
//
// Поведение:
//   • `#include "..."`        — поиск рядом с включающим файлом
//   • повторное включение     — игнорируется (как #pragma once по умолчанию)
//   • не найден файл / цикл   — PreprocessError с указанием путей
//
// includedFiles содержит canonical absolute paths — runtime hot-reload их
// watch'ит для пересборки шейдера при изменении хедера.
std::expected<PreprocessResult, PreprocessError>
PreprocessHlslIncludes(std::string_view source,
                        std::string_view ownerPath);

} // namespace Fire2D::Shaderc
