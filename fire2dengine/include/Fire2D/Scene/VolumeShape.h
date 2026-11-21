#pragma once

#include <cstdint>

namespace Fire2D {

// Форма локального объёма (Volume::isGlobal == false) - в пространстве его объекта.
enum class VolumeShape : uint8_t {
    Box,      // коробка: Volume::center + Volume::size (полный размер)
    Sphere,   // шар: Volume::center + Volume::radius
};

} // namespace Fire2D
