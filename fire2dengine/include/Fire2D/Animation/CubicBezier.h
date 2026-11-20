#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D::Animation {

// Кривая смягчения по двум контрольным точкам (как CSS cubic-bezier и
// интерполяция ключей MMD / After Effects): концы (0,0) и (1,1), точки
// (x1, y1) и (x2, y2), x в [0, 1]. Evaluate(t) - y при x = t.
//   CubicBezier{ 0.25f, 0.1f, 0.25f, 1.0f }.Evaluate(0.5f)   // CSS "ease"
// Линейная - { 0, 0, 1, 1 } (как и любая с x1 == y1, x2 == y2).
struct FIRE2D_EXPORT CubicBezier {
    float x1 = 0.0f, y1 = 0.0f, x2 = 1.0f, y2 = 1.0f;

    bool  IsLinear() const { return x1 == y1 && x2 == y2; }
    // t вне [0, 1] прижимается.
    float Evaluate(float t) const;
};

} // namespace Fire2D::Animation
