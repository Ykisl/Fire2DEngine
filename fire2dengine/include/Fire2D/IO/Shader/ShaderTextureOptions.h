#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Как грузить текстуру по умолчанию Texture2D-свойства (опции в `properties`
// .shader: Filter / Wrap / Mips). Значения перечислений записаны в файле.
struct ShaderTextureOptions {
    enum class Filter : uint8_t { Linear = 0, Nearest = 1 };
    enum class Wrap   : uint8_t { ClampToEdge = 0, Repeat = 1, MirroredRepeat = 2 };

    Filter filter  = Filter::Linear;
    Wrap   wrap    = Wrap::ClampToEdge;
    bool   mipmaps = false;
};

} // namespace Fire2D::IO
