#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

#include <cmath>

namespace Fire2D {

// Общий контракт world-space трансформации (Unity-parity, Quat-rotation).
//
// Реализуется как обычным Transform на GameObject'е, так и RectTransform
// для UI - оба полностью 3D (Vec3+Quat), идентично Unity (где RectTransform :
// Transform и наследует Quaternion rotation). Позволяет писать код, работающий
// с любой системой координат (мировой Sprite или UI-канвас).
//
// Hierarchy (parent/child) НЕ часть этого интерфейса - она живёт на уровне
// GameObject. RectTransform лазит в GameObject::GetParent()->GetComponent<RectTransform>()
// чтобы найти свой "родительский rect".
//
// position() / scale() возвращают Vec3 - Z-ось sort-axis (Unity-parity для
// transparencySortMode и для 3D-перспективы). Физика 2D - implicit Vec3->Vec2
// slice безопасен в большинстве call-sites (см. Vec2.h).
//
// Non-virtual helpers (Rotation2D/SetRotation2D/eulerAngles/forward/right/up)
// реализованы поверх rotation()/SetRotation(Quat) - переиспользуются ВСЕМИ
// наследниками без дублирования кода. SpriteBatch / физика / 2D-anim берут
// `Rotation2D()` - бит-точный Z-axis Euler из Quat.
class FIRE2D_EXPORT ITransform {
public:
    virtual ~ITransform() = default;

    // --- Pure-virtual ядро ---
    virtual Math::Vec3 position() const = 0;
    virtual Math::Quat rotation() const = 0;
    virtual Math::Vec3 scale()    const = 0;

    virtual void SetPosition(Math::Vec3 world) = 0;
    virtual void SetRotation(Math::Quat world) = 0;

    // Размер в world-units. Для обычного Transform смысла не имеет - { 0, 0 }.
    // Для RectTransform - текущий размер прямоугольника после resolve anchors.
    virtual Math::Vec2 size() const { return { 0.0f, 0.0f }; }

    // --- Helper API (non-virtual, поверх rotation()/SetRotation(Quat)) ----

    // 2D Z-axis Euler (радианы) - для SpriteBatch / физики / Tween / Image.
    // Бит-точно для pure-Z rotation; для general 3D - стандартный extract.
    float Rotation2D() const {
        const Math::Quat q = rotation();
        return std::atan2(2.0f * (q.w * q.z + q.x * q.y),
                          1.0f - 2.0f * (q.y * q.y + q.z * q.z));
    }
    void SetRotation2D(float worldZ) {
        SetRotation(Math::Quat::FromAxisAngle(Math::Vec3{ 0.0f, 0.0f, 1.0f }, worldZ));
    }

    // Unity-parity eulerAngles в DEGREES (XYZ-intrinsic, как Quat::FromEuler).
    Math::Vec3 eulerAngles() const {
        const Math::Quat q = rotation();
        const float sx = 2.0f * (q.w * q.x + q.y * q.z);
        const float cx = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
        const float pitch = std::atan2(sx, cx);
        float t = 2.0f * (q.w * q.y - q.z * q.x);
        if (t >  1.0f) t =  1.0f;
        if (t < -1.0f) t = -1.0f;
        const float yaw = std::asin(t);
        const float sz = 2.0f * (q.w * q.z + q.x * q.y);
        const float cz = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
        const float roll = std::atan2(sz, cz);
        return Math::Vec3{ pitch * Math::Rad2Deg,
                           yaw   * Math::Rad2Deg,
                           roll  * Math::Rad2Deg };
    }
    void SetEulerAngles(Math::Vec3 deg) {
        SetRotation(Math::Quat::FromEuler(deg.x * Math::Deg2Rad,
                                          deg.y * Math::Deg2Rad,
                                          deg.z * Math::Deg2Rad));
    }

    // Unity direction helpers (RH-convention: identity → forward=-Z).
    Math::Vec3 forward() const { return rotation() * Math::Vec3{ 0.0f, 0.0f, -1.0f }; }
    Math::Vec3 right()   const { return rotation() * Math::Vec3{ 1.0f, 0.0f,  0.0f }; }
    Math::Vec3 up()      const { return rotation() * Math::Vec3{ 0.0f, 1.0f,  0.0f }; }
};

} // namespace Fire2D
