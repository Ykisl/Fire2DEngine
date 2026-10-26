#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Один размер иконки внутри .fico. dataOffset - байтовое смещение RGBA8-блоба
// (width*height*4 байт, top-down) от начала .fico-блоба.
struct IconImageEntry {
    uint16_t width;
    uint16_t height;
    uint32_t dataOffset;
};
static_assert(sizeof(IconImageEntry) == 8, "IconImageEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
