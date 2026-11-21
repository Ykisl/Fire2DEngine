#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Формат вершинного атрибута в .fgs (u8). Зеркалит RHI::VertexFormat, но записан
// явно - изменение RHI-enum'а не сдвигает значения старых файлов.
enum class SerializedVertexFormat : uint8_t {
    Float32     = 0,
    Float32x2   = 1,
    Float32x3   = 2,
    Float32x4   = 3,
    UInt8x4Norm = 4,
    Int16x2Norm = 5,
};

} // namespace Fire2D::IO
