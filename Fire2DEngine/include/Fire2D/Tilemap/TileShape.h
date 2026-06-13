#pragma once

#include <cstdint>

namespace Fire2D {

// Форма solid-тайла для collision. Box - полная клетка (default).
//
// FLOOR-склоны: тайл solid НИЖЕ линии от (0, hLeft) к (1, hRight) в
// локальных координатах клетки (0..1, Y-up):
//   SlopeUpRight  (45°):   поверхность 0.0 → 1.0  ◢
//   SlopeUpLeft   (45°):   поверхность 1.0 → 0.0  ◣
//   SlopeUpRightLow (22.5°, нижняя половина):  0.0 → 0.5
//   SlopeUpRightHigh(22.5°, верхняя половина): 0.5 → 1.0
//   SlopeUpLeftLow / SlopeUpLeftHigh - зеркально.
//
// STEEP floor-склоны (63.4°, 2:1) - ВЕРТИКАЛЬНАЯ пара клеток. Высоты линии
// выходят за [0,1] и клиппятся в бокс клетки при построении геометрии:
//   SlopeUpRightSteepLow  (нижняя): линия 0.0 → 2.0; surface-сегмент внутри
//       клетки (0,0)-(0.5,1), правее x=0.5 клетка solid на всю высоту.
//   SlopeUpRightSteepHigh (верхняя): линия -1.0 → 1.0; сегмент (0.5,0)-(1,1),
//       левее x=0.5 клетка пустая.
//   SlopeUpLeftSteepLow / SlopeUpLeftSteepHigh - зеркально.
// При дефолтном maxFloorAngle=45° steep-поверхность НЕ пол - тело сползает
// (slide-зоны). Хочешь карабкаться - подними maxFloorAngle.
//
// CEILING-склоны: тайл solid ВЫШЕ линии (своды пещер). Линия = нижняя
// кромка (underside):
//   CeilingDownRight (45°): кромка 1.0 → 0.0 ◥ (спускается вправо)
//   CeilingDownLeft  (45°): кромка 0.0 → 1.0 ◤
//   CeilingDownRightHigh (22.5°, верхняя): 1.0 → 0.5
//   CeilingDownRightLow  (22.5°, нижняя):  0.5 → 0.0
//   CeilingDownLeftLow / CeilingDownLeftHigh - зеркально.
//
// v1 ограничения: steep-ceiling нет; углы фиксированы.
enum class TileShape : uint8_t {
    Box = 0,
    SlopeUpRight,
    SlopeUpLeft,
    SlopeUpRightLow,
    SlopeUpRightHigh,
    SlopeUpLeftLow,
    SlopeUpLeftHigh,
    SlopeUpRightSteepLow,
    SlopeUpRightSteepHigh,
    SlopeUpLeftSteepLow,
    SlopeUpLeftSteepHigh,
    CeilingDownRight,
    CeilingDownLeft,
    CeilingDownRightLow,
    CeilingDownRightHigh,
    CeilingDownLeftLow,
    CeilingDownLeftHigh,
};

// Высоты ЛИНИИ поверхности/кромки на левом/правом краях клетки (local,
// Y-up). Для steep-форм выходят за [0,1] - клиппи в бокс клетки при
// использовании. Для ceiling-форм линия = нижняя кромка solid'а.
inline void TileShape_SurfaceHeights(TileShape s, float& hLeft, float& hRight) {
    switch (s) {
        case TileShape::Box:                   hLeft =  1.0f; hRight = 1.0f; break;
        case TileShape::SlopeUpRight:          hLeft =  0.0f; hRight = 1.0f; break;
        case TileShape::SlopeUpLeft:           hLeft =  1.0f; hRight = 0.0f; break;
        case TileShape::SlopeUpRightLow:       hLeft =  0.0f; hRight = 0.5f; break;
        case TileShape::SlopeUpRightHigh:      hLeft =  0.5f; hRight = 1.0f; break;
        case TileShape::SlopeUpLeftLow:        hLeft =  0.5f; hRight = 0.0f; break;
        case TileShape::SlopeUpLeftHigh:       hLeft =  1.0f; hRight = 0.5f; break;
        case TileShape::SlopeUpRightSteepLow:  hLeft =  0.0f; hRight = 2.0f; break;
        case TileShape::SlopeUpRightSteepHigh: hLeft = -1.0f; hRight = 1.0f; break;
        case TileShape::SlopeUpLeftSteepLow:   hLeft =  2.0f; hRight = 0.0f; break;
        case TileShape::SlopeUpLeftSteepHigh:  hLeft =  1.0f; hRight = -1.0f; break;
        case TileShape::CeilingDownRight:      hLeft =  1.0f; hRight = 0.0f; break;
        case TileShape::CeilingDownLeft:       hLeft =  0.0f; hRight = 1.0f; break;
        case TileShape::CeilingDownRightLow:   hLeft =  0.5f; hRight = 0.0f; break;
        case TileShape::CeilingDownRightHigh:  hLeft =  1.0f; hRight = 0.5f; break;
        case TileShape::CeilingDownLeftLow:    hLeft =  0.0f; hRight = 0.5f; break;
        case TileShape::CeilingDownLeftHigh:   hLeft =  0.5f; hRight = 1.0f; break;
    }
}

inline bool TileShape_IsCeiling(TileShape s) {
    return s >= TileShape::CeilingDownRight;
}

// Floor-склон (solid ниже линии), включая steep. НЕ включает ceiling и Box.
inline bool TileShape_IsFloorSlope(TileShape s) {
    return s != TileShape::Box && !TileShape_IsCeiling(s);
}

// Любая не-box форма (slope или ceiling).
inline bool TileShape_IsSlope(TileShape s) { return s != TileShape::Box; }

inline bool TileShape_IsSteep(TileShape s) {
    return s >= TileShape::SlopeUpRightSteepLow &&
           s <= TileShape::SlopeUpLeftSteepHigh;
}

// Solid-интервал [outLo, outHi] на вертикальной грани клетки (local Y,
// side: -1 = левая грань, +1 = правая). Пустая грань -> lo > hi.
// ЕДИНЫЙ источник для surface-aware internal-edge фильтров: floor-склон
// solid [0, h], ceiling [h, 1], box [0, 1]; steep клампится.
inline void TileShape_EdgeSolidInterval(TileShape s, int side,
                                         float& outLo, float& outHi) {
    float hL, hR;
    TileShape_SurfaceHeights(s, hL, hR);
    float h = (side < 0) ? hL : hR;
    if (h < 0.0f) h = 0.0f;
    if (h > 1.0f) h = 1.0f;
    if (TileShape_IsCeiling(s)) { outLo = h;    outHi = 1.0f; }
    else                        { outLo = 0.0f; outHi = h;    }
}

// Сторона склона, где поверхность/кромка ВЫШЕ: +1 = правая, -1 = левая.
inline int TileShape_HighSide(TileShape s) {
    float hL, hR;
    TileShape_SurfaceHeights(s, hL, hR);
    if (hL > hR) return -1;
    if (hR > hL) return  1;
    return 0;
}

} // namespace Fire2D
