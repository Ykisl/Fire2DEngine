#pragma once

#include "Fire2D/IO/Shader/ShaderProperty.h"
#include "Fire2D/IO/Shader/SubShader.h"

#include <optional>
#include <string>
#include <vector>

// Шейдер на CPU - всё, что хранит шейдерный ассет (Unity: скомпилированный
// Shader - свойства, SubShader'ы, pass'ы с вариантами под все цели). Его читает
// IO::ReadShaderData и пишет компилятор (Fire2DShaderc, IO::WriteShaderData); из
// него создаётся Graphics::Shader::Create. Строится на любом потоке.

namespace Fire2D::IO {

struct ShaderData {
    std::string                 name;
    std::vector<ShaderProperty> properties;
    std::vector<SubShader>      subShaders;
    std::optional<std::string>  fallback;

    // Hot-reload: абсолютный путь к исходному .shader на машине сборки и
    // подключённые .hlsli. На машине игрока файлов может не быть - hot-reload
    // тогда просто молчит.
    std::string                 sourcePath;
    std::vector<std::string>    hotReloadDeps;
};

} // namespace Fire2D::IO
