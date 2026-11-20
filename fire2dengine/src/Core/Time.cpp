#include "Fire2D/Core/Time.h"

namespace Fire2D::Time {

// Unity default = 0.02 (50 Hz). Можно переопределить через SetFixedDeltaTime
// в game-code (typically OnInit).
static float s_FixedDt = 1.0f / 50.0f;

// Per-frame snapped dt (Application::Frame после dt-snap). Init на FixedDt
// чтобы первое чтение до первого Frame'а возвращало разумное значение.
static float s_SmoothDt = 1.0f / 50.0f;

// Raw per-frame dt (Application::Frame в начале кадра). Init = FixedDt по той
// же причине - безопасный fallback до первого Frame'а.
static float s_Dt = 1.0f / 50.0f;

// Unity default maximumDeltaTime = 1/3 s.
static float s_MaxDt = 1.0f / 3.0f;

static uint64_t s_FrameCount = 0;

void  SetFixedDeltaTime(float dt) { if (dt > 0.0f) s_FixedDt = dt; }
float FixedDeltaTime()            { return s_FixedDt; }

void  SetSmoothDeltaTime(float dt) { if (dt > 0.0f) s_SmoothDt = dt; }
float SmoothDeltaTime()            { return s_SmoothDt; }

void  SetDeltaTime(float dt) { if (dt >= 0.0f) s_Dt = dt; }
float DeltaTime()            { return s_Dt; }

void  SetMaximumDeltaTime(float seconds) { s_MaxDt = seconds > 0.0f ? seconds : 0.0f; }
float MaximumDeltaTime()                { return s_MaxDt; }

void     SetFrameCount(uint64_t frame) { s_FrameCount = frame; }
uint64_t FrameCount()                  { return s_FrameCount; }

} // namespace Fire2D::Time
