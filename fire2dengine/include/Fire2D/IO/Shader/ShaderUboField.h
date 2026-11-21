#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Поле внутри MaterialConstants UBO - runtime пишет значения в правильный
// offset, опираясь на эту таблицу (отражение Fire2DShaderc).
struct ShaderUboField {
    // Значения записаны в файле.
    enum class Type : uint8_t {
        Float = 0,
        Vec2  = 1,
        Vec3  = 2,
        Vec4  = 3,
        Mat4  = 4,
    };

    std::string name;
    Type        type   = Type::Float;
    uint32_t    offset = 0;
    uint32_t    size   = 0;
};

} // namespace Fire2D::IO
