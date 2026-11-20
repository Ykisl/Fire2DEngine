#pragma once
#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Mat4.h"
#include <cmath>

namespace Fire2D::Math {

// Кватернион (x, y, z - мнимая часть, w - скалярная). Хранится как
// Vec3 + w, удобно отправлять в GPU. Используется преимущественно
// для будущего 3D-расширения; в 2D-коде обычно хватает float-угла.
struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;

    constexpr Quat() = default;
    constexpr Quat(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    static Quat Identity() { return {}; }

    static Quat FromAxisAngle(Vec3 axis, float rad) {
        const Vec3  a = Normalize(axis);
        const float h = rad * 0.5f;
        const float s = std::sin(h);
        return { a.x * s, a.y * s, a.z * s, std::cos(h) };
    }

    // Euler XYZ в радианах.
    static Quat FromEuler(float pitch, float yaw, float roll) {
        const float cx = std::cos(pitch * 0.5f), sx = std::sin(pitch * 0.5f);
        const float cy = std::cos(yaw   * 0.5f), sy = std::sin(yaw   * 0.5f);
        const float cz = std::cos(roll  * 0.5f), sz = std::sin(roll  * 0.5f);
        return {
            sx * cy * cz - cx * sy * sz,
            cx * sy * cz + sx * cy * sz,
            cx * cy * sz - sx * sy * cz,
            cx * cy * cz + sx * sy * sz,
        };
    }

    // Unity-parity: Quaternion.Euler(x, y, z) - DEGREES (XYZ-intrinsic).
    // Идиома Unity: `transform.rotation = Quat::Euler(0, 0, 45)`.
    static Quat Euler(float xDeg, float yDeg, float zDeg) {
        return FromEuler(xDeg * Deg2Rad, yDeg * Deg2Rad, zDeg * Deg2Rad);
    }
    static Quat Euler(Vec3 deg) {
        return Euler(deg.x, deg.y, deg.z);
    }

    // Unity-parity: Quaternion.AngleAxis(angleDeg, axis) - DEGREES.
    // Деграды-вариант FromAxisAngle. Идиома: `Quat::AngleAxis(90, Vec3{0,0,1})`.
    static Quat AngleAxis(float angleDeg, Vec3 axis) {
        return FromAxisAngle(axis, angleDeg * Deg2Rad);
    }

    // Unity-parity: Quaternion.LookRotation(forward, upwards) в соглашении движка
    // (RH, Identity смотрит вдоль -Z, верх +Y - как Transform::forward()): поворот,
    // при котором -Z уходит в forward, а +Y - в up, выпрямленный перпендикулярно
    // forward. forward нулевой -> Identity; up вдоль forward -> берётся любой
    // перпендикулярный (без вырожденного базиса).
    static Quat LookRotation(Vec3 forward, Vec3 up = Vec3{ 0.0f, 1.0f, 0.0f }) {
        const float len = Math::Length(forward);   // Quat::Length прячет свободную
        if (len < 1e-8f) return Identity();
        const Vec3 f = forward / len;
        Vec3 u = up - f * Math::Dot(up, f);
        if (Math::Length(u) < 1e-4f) {
            const Vec3 other = std::fabs(f.z) < 0.9f ? Vec3{ 0.0f, 0.0f, 1.0f } : Vec3{ 1.0f, 0.0f, 0.0f };
            u = other - f * Math::Dot(other, f);
        }
        u = Math::Normalize(u);
        const Vec3 r = Math::Cross(u, -f);   // right: базис (r, u, -f) правый
        const Vec3 b = -f;             // локальная +Z (назад)
        // Ортонормальная матрица со столбцами r, u, b -> кватернион (Shepperd).
        const float m00 = r.x, m01 = u.x, m02 = b.x;
        const float m10 = r.y, m11 = u.y, m12 = b.y;
        const float m20 = r.z, m21 = u.z, m22 = b.z;
        const float trace = m00 + m11 + m22;
        Quat q;
        if (trace > 0.0f) {
            const float s = std::sqrt(trace + 1.0f) * 2.0f;
            q = { (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s };
        } else if (m00 > m11 && m00 > m22) {
            const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
            q = { 0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s };
        } else if (m11 > m22) {
            const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
            q = { (m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s };
        } else {
            const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
            q = { (m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s };
        }
        return q.Normalized();
    }

    // Unity-parity: Quaternion.FromToRotation(from, to) - кратчайший поворот
    // направления from в направление to. Нулевой вектор -> Identity;
    // противоположные - разворот на 180 вокруг любого перпендикуляра.
    static Quat FromToRotation(Vec3 from, Vec3 to) {
        const float lf = Math::Length(from), lt = Math::Length(to);
        if (lf < 1e-8f || lt < 1e-8f) return Identity();
        const Vec3  a = from / lf, b = to / lt;
        const float d = Math::Dot(a, b);
        if (d > 0.999999f) return Identity();
        if (d < -0.999999f) {
            Vec3 axis = Math::Cross(Vec3{ 1.0f, 0.0f, 0.0f }, a);
            if (Math::Length(axis) < 1e-4f) axis = Math::Cross(Vec3{ 0.0f, 1.0f, 0.0f }, a);
            return FromAxisAngle(axis, 3.14159265358979f);
        }
        // Половинный угол без тригонометрии: q = (a x b, 1 + a.b), нормированный.
        const Vec3 c = Math::Cross(a, b);
        return Quat{ c.x, c.y, c.z, 1.0f + d }.Normalized();
    }

    Quat operator*(const Quat& b) const {
        return {
            w * b.x + x * b.w + y * b.z - z * b.y,
            w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w,
            w * b.w - x * b.x - y * b.y - z * b.z,
        };
    }

    // Поворот вектора кватернионом: v' = q * v * q⁻¹ (оптимизированная форма).
    Vec3 operator*(Vec3 v) const {
        const Vec3 u{ x, y, z };
        const Vec3 t = 2.0f * Cross(u, v);
        return v + t * w + Cross(u, t);
    }

    Quat  Conjugate() const { return { -x, -y, -z, w }; }
    float LengthSq()  const { return x*x + y*y + z*z + w*w; }
    float Length()    const { return std::sqrt(LengthSq()); }

    Quat Normalized() const {
        const float l = Length();
        if (l <= 0.0f) return Identity();
        const float inv = 1.0f / l;
        return { x * inv, y * inv, z * inv, w * inv };
    }

    Mat4 ToMat4() const {
        const float xx = x * x, yy = y * y, zz = z * z;
        const float xy = x * y, xz = x * z, yz = y * z;
        const float wx = w * x, wy = w * y, wz = w * z;
        Mat4 r{};
        r(0,0) = 1.0f - 2.0f * (yy + zz);
        r(0,1) =        2.0f * (xy + wz);
        r(0,2) =        2.0f * (xz - wy);
        r(1,0) =        2.0f * (xy - wz);
        r(1,1) = 1.0f - 2.0f * (xx + zz);
        r(1,2) =        2.0f * (yz + wx);
        r(2,0) =        2.0f * (xz + wy);
        r(2,1) =        2.0f * (yz - wx);
        r(2,2) = 1.0f - 2.0f * (xx + yy);
        r(3,3) = 1.0f;
        return r;
    }

    float*       Data()       { return &x; }
    const float* Data() const { return &x; }
};

inline float Dot(const Quat& a, const Quat& b) {
    return a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w;
}

// Сферическая интерполяция.
inline Quat Slerp(Quat a, Quat b, float t) {
    float d = Dot(a, b);
    if (d < 0.0f) { b = { -b.x, -b.y, -b.z, -b.w }; d = -d; }
    if (d > 0.9995f) {
        // Линейно с нормализацией - источники слишком близки.
        return Quat{
            a.x + t * (b.x - a.x),
            a.y + t * (b.y - a.y),
            a.z + t * (b.z - a.z),
            a.w + t * (b.w - a.w),
        }.Normalized();
    }
    const float theta0 = std::acos(d);
    const float theta  = theta0 * t;
    const float sinT0  = std::sin(theta0);
    const float s1 = std::cos(theta) - d * std::sin(theta) / sinT0;
    const float s2 = std::sin(theta) / sinT0;
    return {
        a.x * s1 + b.x * s2,
        a.y * s1 + b.y * s2,
        a.z * s1 + b.z * s2,
        a.w * s1 + b.w * s2,
    };
}

} // namespace Fire2D::Math
