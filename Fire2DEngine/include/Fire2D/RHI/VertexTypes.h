#pragma once

#include <cstdint>
#include <vector>

namespace Fire2D::RHI {

enum class VertexFormat : uint8_t {
    Float32,
    Float32x2,
    Float32x3,
    Float32x4,
    UInt8x4Norm, // 4 байта, нормализованы в [0,1] (цвет)
    Int16x2Norm,
};

struct VertexAttribute {
    uint32_t     location = 0;     // = layout(location = N) в GLSL
    VertexFormat format   = VertexFormat::Float32;
    uint32_t     offset   = 0;     // байтов от начала вершины
};

struct VertexLayout {
    uint32_t stride = 0;           // размер одной вершины в байтах
    std::vector<VertexAttribute> attributes;
};

} // namespace Fire2D::RHI
