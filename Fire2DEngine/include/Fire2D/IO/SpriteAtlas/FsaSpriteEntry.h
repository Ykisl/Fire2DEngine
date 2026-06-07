#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Один sprite внутри .fsa — name + UV rect (нормализован 0..1) + размер
// в пикселях + pivot (нормализован 0..1, default 0.5/0.5 = центр).
//
// UV учитывает half-texel inset который Fire2DAtlasc применяет к каждому
// sprite — защита от texel-bleeding на границах при scrolling/zoom.
struct FsaSpriteEntry {
    uint32_t nameOffset;   // в string pool
    uint16_t nameLen;
    uint16_t reserved0;
    float    uvX;
    float    uvY;
    float    uvW;
    float    uvH;
    uint32_t pixelW;       // ширина sprite в пикселях атласа
    uint32_t pixelH;
    float    pivotX;       // 0..1; default 0.5 (центр)
    float    pivotY;
};
static_assert(sizeof(FsaSpriteEntry) == 40, "FsaSpriteEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
