#pragma once

// Mathf — аналог UnityEngine.Mathf. Тонкие обёртки над <cmath> + специфичные
// Unity-функции: MoveTowards, DeltaAngle, LerpAngle, PingPong, Repeat, SmoothDamp.
//
// Базовые функции (Clamp, Lerp, Min, Max, SmoothStep, Saturate) уже определены
// в Fire2D:: (Math.h). Mathf их реэкспортирует, чтобы можно было писать в
// Unity-стиле: Mathf::Clamp(...), Mathf::Lerp(...).

#include "Fire2D/Math/Math.h"

#include <cmath>
#include <limits>

namespace Fire2D::Math::Mathf {

// --- Константы ------------------------------------------------------------
inline constexpr float PI          = Fire2D::Math::Pi;
inline constexpr float Deg2Rad     = Fire2D::Math::Deg2Rad;
inline constexpr float Rad2Deg     = Fire2D::Math::Rad2Deg;
inline constexpr float Epsilon     = 1e-6f;
// Геометрический tolerance (world units) - см. Math/Constants.h.
inline constexpr float GeometryEpsilon = Fire2D::Math::GeometryEpsilon;
inline const     float Infinity    = std::numeric_limits<float>::infinity();
inline const     float NegInfinity = -std::numeric_limits<float>::infinity();

// --- Базовое --------------------------------------------------------------
inline float Abs(float v)      { return v < 0.0f ? -v : v; }
inline int   Abs(int v)        { return v < 0 ? -v : v; }
inline float Sign(float v)     { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }

inline bool  Approximately(float a, float b) {
    const float abs_a = Abs(a), abs_b = Abs(b);
    const float m = Fire2D::Math::Max(abs_a, abs_b);
    return Abs(a - b) < Fire2D::Math::Max(1e-6f * m, Epsilon * 8.0f);
}

// --- Округление -----------------------------------------------------------
inline float Floor(float v) { return std::floor(v); }
inline float Ceil(float v)  { return std::ceil(v); }
inline float Round(float v) { return std::round(v); }
inline int   FloorToInt(float v) { return static_cast<int>(std::floor(v)); }
inline int   CeilToInt(float v)  { return static_cast<int>(std::ceil(v)); }
inline int   RoundToInt(float v) { return static_cast<int>(std::round(v)); }

// --- Степени / логарифмы --------------------------------------------------
inline float Sqrt(float v)                  { return std::sqrt(v); }
inline float Pow(float x, float y)          { return std::pow(x, y); }
inline float Exp(float v)                   { return std::exp(v); }
inline float Log(float v)                   { return std::log(v); }
inline float Log(float v, float base)       { return std::log(v) / std::log(base); }
inline float Log2(float v)                  { return std::log2(v); }
inline float Log10(float v)                 { return std::log10(v); }

// --- Тригонометрия --------------------------------------------------------
inline float Sin(float rad)            { return std::sin(rad); }
inline float Cos(float rad)            { return std::cos(rad); }
inline float Tan(float rad)            { return std::tan(rad); }
inline float Asin(float v)             { return std::asin(v); }
inline float Acos(float v)             { return std::acos(v); }
inline float Atan(float v)             { return std::atan(v); }
inline float Atan2(float y, float x)   { return std::atan2(y, x); }

// --- Min/Max/Clamp (реэкспорт из Fire2D::Math) ---------------------------
// Поднимаются из родительского Fire2D::Math, но явный using делает их видимыми
// под именем Mathf::Min, Mathf::Clamp снаружи (Unity-style).
using Fire2D::Math::Min;
using Fire2D::Math::Max;
using Fire2D::Math::Clamp;
inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// --- Lerp / Saturate / SmoothStep ----------------------------------------
using Fire2D::Math::Lerp;
using Fire2D::Math::Saturate;
using Fire2D::Math::SmoothStep;

inline float LerpUnclamped(float a, float b, float t) {
    return a + (b - a) * t;
}
inline float InverseLerp(float a, float b, float v) {
    if (Approximately(a, b)) return 0.0f;
    return Clamp01((v - a) / (b - a));
}

// --- Углы (радианы) -------------------------------------------------------
// Repeat — зациклить значение в [0, length).
inline float Repeat(float t, float length) {
    return Clamp(t - std::floor(t / length) * length, 0.0f, length);
}
// PingPong — 0 → length → 0 → length → …
inline float PingPong(float t, float length) {
    t = Repeat(t, length * 2.0f);
    return length - Abs(t - length);
}
// Кратчайшая разница между углами (учитывает оборот). Результат в (-Pi, Pi].
inline float DeltaAngle(float current, float target) {
    float d = std::fmod(target - current, Fire2D::Math::Tau);
    if (d > Fire2D::Math::Pi)  d -= Fire2D::Math::Tau;
    if (d < -Fire2D::Math::Pi) d += Fire2D::Math::Tau;
    return d;
}
// Интерполяция углов по кратчайшему пути.
inline float LerpAngle(float a, float b, float t) {
    float delta = Repeat(b - a, Fire2D::Math::Tau);
    if (delta > Fire2D::Math::Pi) delta -= Fire2D::Math::Tau;
    return a + delta * Clamp01(t);
}

// --- Движение к цели ------------------------------------------------------
// Подвинуть current к target не более чем на maxDelta.
inline float MoveTowards(float current, float target, float maxDelta) {
    if (Abs(target - current) <= maxDelta) return target;
    return current + Sign(target - current) * maxDelta;
}
// То же для углов — по кратчайшему пути.
inline float MoveTowardsAngle(float current, float target, float maxDelta) {
    const float delta = DeltaAngle(current, target);
    if (-maxDelta < delta && delta < maxDelta) return target;
    target = current + delta;
    return MoveTowards(current, target, maxDelta);
}

// --- SmoothDamp (критически-задемпфированная пружина, как в Unity) --------
// currentVelocity — state, сохраняется между вызовами (передавай по ссылке).
// smoothTime — время ≈-приближения к цели (секунды).
// maxSpeed — ограничение скорости (Infinity — без ограничения).
inline float SmoothDamp(float current, float target, float& currentVelocity,
                        float smoothTime, float maxSpeed, float dt)
{
    // dt <= 0 - no-op: нет времени - нет движения. Без guard'а ветка
    // overshoot-clamp'а при current == target (объект сошёлся с целью)
    // делила 0/0 → NaN в currentVelocity, который разъедал caller-state
    // (camera follow: чёрные NaN-кадры + телепорт при "восстановлении").
    // dt = 0 реален: VBLANK-staircase время при драйверном vsync-off
    // отдаёт нулевые dt между refresh'ами.
    if (dt <= 0.0f) {
        return current;
    }

    smoothTime = Max(0.0001f, smoothTime);
    const float omega = 2.0f / smoothTime;
    const float x  = omega * dt;
    const float ex = 1.0f / (1.0f + x + 0.48f*x*x + 0.235f*x*x*x);

    float change       = current - target;
    const float origTo = target;
    const float maxCh  = maxSpeed * smoothTime;
    change = Clamp(change, -maxCh, maxCh);
    target = current - change;

    const float temp = (currentVelocity + omega * change) * dt;
    currentVelocity  = (currentVelocity - omega * temp) * ex;
    float output     = target + (change + temp) * ex;

    // Не перескакивать через цель. Velocity = 0 явно: формула Unity
    // (output - origTo)/dt после присваивания всегда ноль, а деление
    // на dt - лишний риск.
    if ((origTo - current > 0.0f) == (output > origTo)) {
        output          = origTo;
        currentVelocity = 0.0f;
    }
    return output;
}

inline float SmoothDamp(float current, float target, float& currentVelocity,
                        float smoothTime, float dt)
{
    return SmoothDamp(current, target, currentVelocity, smoothTime, Infinity, dt);
}

// То же для углов (по кратчайшему пути).
inline float SmoothDampAngle(float current, float target, float& currentVelocity,
                             float smoothTime, float maxSpeed, float dt)
{
    target = current + DeltaAngle(current, target);
    return SmoothDamp(current, target, currentVelocity, smoothTime, maxSpeed, dt);
}

} // namespace Fire2D::Math::Mathf
