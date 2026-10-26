#include "Fire2D/Physics/Body2D.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void Body2D::OnAttach() {
    if (!gameObject) return;
    m_PrevPos = gameObject->transform.position();
    m_PrevRot = gameObject->transform.rotation();
}

void Body2D::OnHierarchyActivityChanged(bool nowActive) {
    // На re-activation: пересоздаём prev-snapshot. Объект мог быть перемещён
    // game-кодом пока был inactive (валидно: transform-запись разрешена) -
    // без re-snapshot первый кадр render'а лерпал бы из старой позиции.
    if (nowActive && gameObject) {
        m_PrevPos = gameObject->transform.position();
        m_PrevRot = gameObject->transform.rotation();
    }
}

void Body2D::SnapshotPreStep() {
    if (!gameObject) return;
    m_PrevPos = gameObject->transform.position();
    m_PrevRot = gameObject->transform.rotation();
}

bool Body2D::RenderPositionOverride(float alpha, Math::Vec2& out) const {
    if (interpolation == BodyInterpolation::None || !gameObject) return false;
    const Math::Vec2 cur = gameObject->transform.position();
    out.x = m_PrevPos.x + (cur.x - m_PrevPos.x) * alpha;
    out.y = m_PrevPos.y + (cur.y - m_PrevPos.y) * alpha;
    return true;
}

bool Body2D::RenderRotationOverride(float alpha, Math::Quat& out) const {
    if (interpolation == BodyInterpolation::None || !gameObject) return false;
    // Slerp - корректная shortest-arc интерполяция; для pure-Z (2D physics
    // случай) идентична float-lerp по углу с точностью до численной погрешности,
    // но генерализуется на 3D без специальной логики.
    out = Math::Slerp(m_PrevRot, gameObject->transform.rotation(), alpha);
    return true;
}

} // namespace Fire2D
