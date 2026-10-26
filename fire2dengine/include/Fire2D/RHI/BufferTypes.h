#pragma once

#include <cstdint>
#include <cstddef>
#include <string_view>

namespace Fire2D::RHI {

enum class BufferUsage : uint8_t {
    Vertex,
    Index,
    Uniform,
};

enum class BufferAccess : uint8_t {
    Static,   // редко обновляется (GL_STATIC_DRAW)
    Dynamic,  // часто обновляется (GL_DYNAMIC_DRAW)
    Stream,   // перезаписывается каждый кадр (GL_STREAM_DRAW)
};

enum class IndexFormat : uint8_t {
    UInt16,
    UInt32,
};

struct BufferDesc {
    BufferUsage  usage  = BufferUsage::Vertex;
    BufferAccess access = BufferAccess::Static;
    size_t       size   = 0;
    const void*  initialData = nullptr; // nullptr = пустой буфер
    std::string_view debugName = {};
};

} // namespace Fire2D::RHI
