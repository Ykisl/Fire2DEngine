#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/SpringBoneColliderShape.h"

namespace Fire2D {

// Тело, сквозь которое не проходят цепочки SpringBone (голова для ушей и
// волос, грудь для прядей). Форма - в пространстве объекта (кости), как у
// коллайдера PhysBone / Unity CapsuleCollider: шар радиуса radius в center или
// капсула с центром center, осью rotation * Y и полной длиной height (вместе
// с полусферами). Масштаб объекта не учитывается.
class FIRE2D_EXPORT SpringBoneCollider : public Component {
public:
    SpringBoneColliderShape shape = SpringBoneColliderShape::Sphere;
    Math::Vec3 center{ 0.0f, 0.0f, 0.0f };   // локально
    Math::Quat rotation;                      // локально; ось капсулы - rotation * Y
    float      radius = 0.05f;
    float      height = 0.0f;                 // капсула: полная длина, >= 2 * radius

    // Точка p (с радиусом pointRadius) снаружи тела: если внутри - выталкивается
    // по нормали к поверхности. true - вытолкнута.
    bool PushOut(Math::Vec3& p, float pointRadius) const;
};

} // namespace Fire2D
