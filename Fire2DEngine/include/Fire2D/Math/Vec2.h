#pragma once
#include <cmath>

namespace Fire2D::Math {

struct Vec3; // forward declaration - implicit slice ctor defined below

struct Vec2 {
    float x = 0.0f, y = 0.0f;

    constexpr Vec2() = default;
    // Broadcast ctor EXPLICIT (Vec2 v(5) - ok, Vec2 v = 5 - ошибка). Если
    // оставить implicit - в SetPosition({x, y}) brace-init становится
    // двусмысленным: Vec2(float, float) vs Vec3(Vec2(float), float). С
    // explicit-broadcast двушаговая цепочка float -> Vec2 -> Vec3 не работает.
    explicit constexpr Vec2(float s) : x(s), y(s) {}
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}
    // Implicit slice from Vec3 - semantic for a 2D engine where Z is sort-only.
    // Defined inline below (needs Vec3 to be complete).
    Vec2(const Vec3& v);

    // --- Операторы ---------------------------------------------------------
    constexpr Vec2 operator-() const        { return { -x, -y }; }
    constexpr Vec2 operator+(Vec2 b) const  { return { x + b.x, y + b.y }; }
    constexpr Vec2 operator-(Vec2 b) const  { return { x - b.x, y - b.y }; }
    constexpr Vec2 operator*(Vec2 b) const  { return { x * b.x, y * b.y }; }
    constexpr Vec2 operator/(Vec2 b) const  { return { x / b.x, y / b.y }; }
    constexpr Vec2 operator*(float s) const { return { x * s, y * s }; }
    constexpr Vec2 operator/(float s) const { return { x / s, y / s }; }

    Vec2& operator+=(Vec2 b)  { x += b.x; y += b.y; return *this; }
    Vec2& operator-=(Vec2 b)  { x -= b.x; y -= b.y; return *this; }
    Vec2& operator*=(float s) { x *= s; y *= s; return *this; }
    Vec2& operator/=(float s) { x /= s; y /= s; return *this; }

    constexpr bool operator==(Vec2 b) const { return x == b.x && y == b.y; }
    constexpr bool operator!=(Vec2 b) const { return !(*this == b); }

    float*       Data()       { return &x; }
    const float* Data() const { return &x; }

    // --- Instance-методы (Unity properties → методы в C++) -----------------
    // v.magnitude / v.sqrMagnitude / v.normalized
    float           Magnitude()    const { return std::sqrt(x*x + y*y); }
    constexpr float SqrMagnitude() const { return x*x + y*y; }
    Vec2  Normalized()   const {
        const float l = Magnitude();
        return l > 0.0f ? Vec2{ x/l, y/l } : Vec2{ 0.0f, 0.0f };
    }
    // Мутирующая версия (Unity v.Normalize()).
    void  Normalize() {
        const float l = Magnitude();
        if (l > 0.0f) { x /= l; y /= l; }
    }
    void  Set(float nx, float ny) { x = nx; y = ny; }

    // --- Константы (Unity Vector2.zero и т.п.) -----------------------------
    static constexpr Vec2 Zero()  { return {  0.0f,  0.0f }; }
    static constexpr Vec2 One()   { return {  1.0f,  1.0f }; }
    static constexpr Vec2 Up()    { return {  0.0f,  1.0f }; }
    static constexpr Vec2 Down()  { return {  0.0f, -1.0f }; }
    static constexpr Vec2 Left()  { return { -1.0f,  0.0f }; }
    static constexpr Vec2 Right() { return {  1.0f,  0.0f }; }

    // --- Static-API (Unity Vector2.Distance и т.п.) ------------------------
    static float Distance(Vec2 a, Vec2 b) {
        const float dx = a.x - b.x, dy = a.y - b.y;
        return std::sqrt(dx*dx + dy*dy);
    }
    static float SqrDistance(Vec2 a, Vec2 b) {
        const float dx = a.x - b.x, dy = a.y - b.y;
        return dx*dx + dy*dy;
    }
    static constexpr float Dot(Vec2 a, Vec2 b) { return a.x*b.x + a.y*b.y; }
    // 2D cross - скаляр. Знак - ориентация поворота от a к b.
    static constexpr float Cross(Vec2 a, Vec2 b) { return a.x*b.y - a.y*b.x; }

    static constexpr Vec2 Scale(Vec2 a, Vec2 b) { return { a.x*b.x, a.y*b.y }; }
    static constexpr Vec2 Min(Vec2 a, Vec2 b)   {
        return { a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y };
    }
    static constexpr Vec2 Max(Vec2 a, Vec2 b)   {
        return { a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y };
    }
    // +90° (как Unity Vector2.Perpendicular).
    static constexpr Vec2 Perpendicular(Vec2 v) { return { -v.y, v.x }; }

    static constexpr Vec2 Lerp(Vec2 a, Vec2 b, float t) {
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
    }
    static constexpr Vec2 LerpUnclamped(Vec2 a, Vec2 b, float t) {
        return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
    }

    // Подвинуть current к target не более чем на maxDelta (по прямой в мире).
    static Vec2 MoveTowards(Vec2 current, Vec2 target, float maxDelta) {
        const float dx = target.x - current.x, dy = target.y - current.y;
        const float d2 = dx*dx + dy*dy;
        if (d2 == 0.0f || (maxDelta >= 0.0f && d2 <= maxDelta*maxDelta))
            return target;
        const float d = std::sqrt(d2);
        return { current.x + dx/d*maxDelta, current.y + dy/d*maxDelta };
    }

    // Отражение direction от плоскости с нормалью normal (нормаль не обязана быть unit).
    static Vec2 Reflect(Vec2 inDirection, Vec2 normal) {
        const float f = -2.0f * Dot(normal, inDirection);
        return { inDirection.x + f*normal.x, inDirection.y + f*normal.y };
    }

    // Ограничить длину вектора максимальным значением.
    static Vec2 ClampMagnitude(Vec2 v, float maxLength) {
        const float m2 = v.x*v.x + v.y*v.y;
        if (m2 > maxLength*maxLength) {
            const float m = std::sqrt(m2);
            return { v.x/m * maxLength, v.y/m * maxLength };
        }
        return v;
    }

    // Unsigned-угол между векторами в радианах, [0, Pi].
    static float Angle(Vec2 from, Vec2 to) {
        const float denom = std::sqrt(from.SqrMagnitude() * to.SqrMagnitude());
        if (denom < 1e-15f) return 0.0f;
        float c = Dot(from, to) / denom;
        if (c < -1.0f) c = -1.0f; else if (c > 1.0f) c = 1.0f;
        return std::acos(c);
    }

    // Signed-угол, [-Pi, Pi]. Положительный - поворот против часовой стрелки (Y-up).
    static float SignedAngle(Vec2 from, Vec2 to) {
        const float a = Angle(from, to);
        return (Cross(from, to) < 0.0f) ? -a : a;
    }

    // Демпфированная интерполяция - критически-задемпфированная пружина,
    // как UnityEngine.Vector2.SmoothDamp. currentVelocity - state, передавай по ref.
    static Vec2 SmoothDamp(Vec2 current, Vec2 target, Vec2& currentVelocity,
                           float smoothTime, float maxSpeed, float dt)
    {
        // dt <= 0 - no-op (см. Mathf::SmoothDamp: guard от NaN при
        // VBLANK-staircase времени с нулевыми dt).
        if (dt <= 0.0f) {
            return current;
        }

        if (smoothTime < 0.0001f) smoothTime = 0.0001f;
        const float omega = 2.0f / smoothTime;
        const float xx = omega * dt;
        const float ex = 1.0f / (1.0f + xx + 0.48f*xx*xx + 0.235f*xx*xx*xx);

        Vec2 change = { current.x - target.x, current.y - target.y };
        const Vec2 origTo = target;
        // Ограничение скорости - как круг радиуса maxChange.
        const float maxCh  = maxSpeed * smoothTime;
        const float maxCh2 = maxCh * maxCh;
        const float sqMag  = change.x*change.x + change.y*change.y;
        if (sqMag > maxCh2) {
            const float m = std::sqrt(sqMag);
            change = { change.x/m*maxCh, change.y/m*maxCh };
        }
        target = { current.x - change.x, current.y - change.y };

        const Vec2 temp = {
            (currentVelocity.x + omega * change.x) * dt,
            (currentVelocity.y + omega * change.y) * dt
        };
        currentVelocity = {
            (currentVelocity.x - omega * temp.x) * ex,
            (currentVelocity.y - omega * temp.y) * ex
        };
        Vec2 output = {
            target.x + (change.x + temp.x) * ex,
            target.y + (change.y + temp.y) * ex
        };

        // Не перескакивать через цель.
        const float dotOrig =
            (origTo.x - current.x) * (output.x - origTo.x) +
            (origTo.y - current.y) * (output.y - origTo.y);
        if (dotOrig > 0.0f) {
            output = origTo;
            currentVelocity = { 0.0f, 0.0f };   // прибыли; без деления на dt
        }
        return output;
    }

    // Перегрузка без maxSpeed (бесконечная скорость).
    static Vec2 SmoothDamp(Vec2 current, Vec2 target, Vec2& currentVelocity,
                           float smoothTime, float dt)
    {
        return SmoothDamp(current, target, currentVelocity, smoothTime, 1e30f, dt);
    }
};

// --- Псевдоним Unity-стиля: Vector2 = Vec2 ---------------------------------
using Vector2 = Vec2;

// --- Свободные функции (совместимость + короткие имена) --------------------
constexpr Vec2 operator*(float s, Vec2 v) { return v * s; }

inline constexpr float Dot(Vec2 a, Vec2 b)      { return Vec2::Dot(a, b); }
inline constexpr float Cross(Vec2 a, Vec2 b)    { return Vec2::Cross(a, b); }
inline constexpr float LengthSq(Vec2 v)         { return v.SqrMagnitude(); }
inline           float Length(Vec2 v)           { return v.Magnitude(); }
inline           Vec2  Normalize(Vec2 v)        { return v.Normalized(); }
inline constexpr Vec2  Perpendicular(Vec2 v)    { return Vec2::Perpendicular(v); }

} // namespace Fire2D::Math

// Vec3 is forward-declared above; Vec2(const Vec3&) is defined inline here so
// that any TU that includes Vec2.h also gets the slice ctor body. Include order
// (Vec2 → Vec3 → inline Vec2::Vec2(const Vec3&)) avoids circular #include.
#include "Fire2D/Math/Vec3.h"
