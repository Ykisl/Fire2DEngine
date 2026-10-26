#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Битовые флаги FresFpckEntry::flags.
//
// Inline   = .fpck blob лежит внутри .fres по fileOffset/fileSize
// External = .fpck - отдельный файл рядом, путь = name из string pool
//
// Inline и External - взаимоисключающие. Один должен быть выставлен.
enum class FresFpckFlags : uint16_t {
    None     = 0,
    Inline   = 1u << 0,
    External = 1u << 1,
};

} // namespace Fire2D::IO
