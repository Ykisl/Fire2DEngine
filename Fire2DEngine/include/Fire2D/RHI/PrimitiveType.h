#pragma once

#include <cstdint>

namespace Fire2D::RHI {

// Тип примитива, в который собираются вершины при отрисовке.
// Задаётся в PipelineDesc; меняется на уровне создания pipeline,
// не каждый draw call.
enum class PrimitiveType : uint8_t {
    Triangles,
    TriangleStrip,
    Lines,
    LineStrip,
    Points,
};

} // namespace Fire2D::RHI
