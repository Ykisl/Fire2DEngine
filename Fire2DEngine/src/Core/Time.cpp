#include "Fire2D/Core/Time.h"

namespace Fire2D::Time {

// Unity default = 0.02 (50 Hz). Можно переопределить через SetFixedDeltaTime
// в game-code (typically OnInit).
static float s_FixedDt = 1.0f / 50.0f;

void  SetFixedDeltaTime(float dt) { if (dt > 0.0f) s_FixedDt = dt; }
float FixedDeltaTime()            { return s_FixedDt; }

} // namespace Fire2D::Time
