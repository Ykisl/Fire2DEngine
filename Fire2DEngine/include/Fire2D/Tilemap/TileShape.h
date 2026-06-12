#pragma once

#include <cstdint>

namespace Fire2D {

// Форма solid-тайла для collision. Box - полная клетка (default). Slope -
// наклонная поверхность: тайл solid НИЖЕ линии от (0, hLeft) к (1, hRight)
// в локальных координатах клетки (0..1, Y-up).
//
//   SlopeUpRight  (45°):   поверхность 0.0 → 1.0  ◢
//   SlopeUpLeft   (45°):   поверхность 1.0 → 0.0  ◣
//   SlopeUpRightLow (22.5°, нижняя половина):  0.0 → 0.5
//   SlopeUpRightHigh(22.5°, верхняя половина): 0.5 → 1.0
//   SlopeUpLeftLow / SlopeUpLeftHigh - зеркально.
//
// 22.5°-склон занимает ДВЕ клетки: Low (подножие) + High (вершина) рядом.
// Поверхность непрерывна: Low заканчивается на 0.5, High начинается с 0.5.
//
// v1 ограничения: только floor-slopes (поверхность сверху, solid снизу) -
// потолочных склонов нет; только эти фиксированные углы.
enum class TileShape : uint8_t {
    Box = 0,
    SlopeUpRight,
    SlopeUpLeft,
    SlopeUpRightLow,
    SlopeUpRightHigh,
    SlopeUpLeftLow,
    SlopeUpLeftHigh,
};

// Высоты поверхности на левом/правом краях клетки (local 0..1).
inline void TileShape_SurfaceHeights(TileShape s, float& hLeft, float& hRight) {
    switch (s) {
        case TileShape::Box:              hLeft = 1.0f; hRight = 1.0f; break;
        case TileShape::SlopeUpRight:     hLeft = 0.0f; hRight = 1.0f; break;
        case TileShape::SlopeUpLeft:      hLeft = 1.0f; hRight = 0.0f; break;
        case TileShape::SlopeUpRightLow:  hLeft = 0.0f; hRight = 0.5f; break;
        case TileShape::SlopeUpRightHigh: hLeft = 0.5f; hRight = 1.0f; break;
        case TileShape::SlopeUpLeftLow:   hLeft = 0.5f; hRight = 0.0f; break;
        case TileShape::SlopeUpLeftHigh:  hLeft = 1.0f; hRight = 0.5f; break;
    }
}

inline bool TileShape_IsSlope(TileShape s) { return s != TileShape::Box; }

// Сторона склона, где поверхность ВЫШЕ (high side): +1 = правая, -1 = левая.
inline int TileShape_HighSide(TileShape s) {
    switch (s) {
        case TileShape::SlopeUpRight:
        case TileShape::SlopeUpRightLow:
        case TileShape::SlopeUpRightHigh: return  1;
        case TileShape::SlopeUpLeft:
        case TileShape::SlopeUpLeftLow:
        case TileShape::SlopeUpLeftHigh:  return -1;
        case TileShape::Box:              return  0;
    }
    return 0;
}

} // namespace Fire2D
