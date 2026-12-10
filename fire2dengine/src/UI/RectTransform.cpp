#include "Fire2D/UI/RectTransform.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Canvas.h"

#include <cmath>

namespace Fire2D::UI {

using Math::Rect;
using Math::Vec2;

// Поиск parent-rect:
//   1. Если GameObject-родитель имеет RectTransform → его GetRect().
//   2. Если Canvas среди предков → его ReferenceRect().
//   3. Иначе fallback 1920×1080.
Rect RectTransform::ParentRect() const {
    if (!gameObject) return { 0.0f, 0.0f, 1920.0f, 1080.0f };

    if (auto* parent = gameObject->GetParent()) {
        if (auto* prt = parent->FindComponent<RectTransform>()) {
            return prt->GetRect();
        }
    }

    if (auto* canvas = FindCanvasInAncestors(gameObject)) {
        return canvas->ReferenceRect();
    }

    return { 0.0f, 0.0f, 1920.0f, 1080.0f };
}

// Unity-style resolve:
//   anchorRect = (parent.min + parent.size*anchorMin,
//                 parent.min + parent.size*anchorMax)
//   anchorRefPoint = anchorRect.min + (anchorRect.size) * pivot
//   logicalSize    = anchorRect.size + sizeDelta
//   myPivotPoint   = anchorRefPoint + anchoredPosition
//   renderSize     = logicalSize * localScale   ← scale около pivot
//   rect.min       = myPivotPoint - renderSize * pivot
//
// localScale применяется ВОКРУГ pivot point - он остаётся на месте, а rect
// растёт/уменьшается вокруг него. Поскольку ParentRect() возвращает
// parent->GetRect() (уже scaled), масштаб компонуется по родительской
// цепочке естественно: ребёнок наследует scaled parent rect через анкоры.
Rect RectTransform::GetRect() const {
    const Rect parent   = ParentRect();
    const Vec2 pMin     = { parent.x, parent.y };
    const Vec2 pSize    = { parent.width, parent.height };

    const Vec2 aMinPos  = { pMin.x + pSize.x * anchorMin.x,
                            pMin.y + pSize.y * anchorMin.y };
    const Vec2 aMaxPos  = { pMin.x + pSize.x * anchorMax.x,
                            pMin.y + pSize.y * anchorMax.y };
    const Vec2 aSpan    = { aMaxPos.x - aMinPos.x, aMaxPos.y - aMinPos.y };

    const Vec2 refPoint = { aMinPos.x + aSpan.x * pivot.x,
                            aMinPos.y + aSpan.y * pivot.y };

    const Vec2 logical  = { aSpan.x + sizeDelta.x,
                            aSpan.y + sizeDelta.y };

    const Vec2 myPivot  = { refPoint.x + anchoredPosition.x,
                            refPoint.y + anchoredPosition.y };

    const Vec2 render   = { logical.x * localScale.x,
                            logical.y * localScale.y };

    return { myPivot.x - render.x * pivot.x,
             myPivot.y - render.y * pivot.y,
             render.x, render.y };
}

Rect RectTransform::GetHitRect() const {
    const Rect rect = GetRect();
    const Vec2 slop = { std::max(0.0f, hitSlop.x), std::max(0.0f, hitSlop.y) };
    return { rect.x - slop.x, rect.y - slop.y,
             rect.width + slop.x * 2.0f, rect.height + slop.y * 2.0f };
}

Math::Vec3 RectTransform::position() const {
    const Rect r = GetRect();
    return Math::Vec3{ r.x + r.width * pivot.x, r.y + r.height * pivot.y, 0.0f };
}

Math::Quat RectTransform::rotation() const {
    if (!gameObject) return localRotation;
    if (auto* parent = gameObject->GetParent()) {
        if (auto* prt = parent->FindComponent<RectTransform>()) {
            // Right-multiply: world.rot = parent.world.rot * local.rot
            return prt->rotation() * localRotation;
        }
    }
    return localRotation;
}

Math::Vec3 RectTransform::scale() const {
    if (!gameObject) return Math::Vec3{ localScale.x, localScale.y, 1.0f };
    if (auto* parent = gameObject->GetParent()) {
        if (auto* prt = parent->FindComponent<RectTransform>()) {
            const Math::Vec3 ps = prt->scale();
            return Math::Vec3{ ps.x * localScale.x, ps.y * localScale.y, 1.0f };
        }
    }
    return Math::Vec3{ localScale.x, localScale.y, 1.0f };
}

// SetPosition: меняем anchoredPosition так, чтобы pivot-point оказался в world.xy.
// Z игнорируется - UI работает в 2D-overlay.
void RectTransform::SetPosition(Math::Vec3 world) {
    const Rect r        = GetRect();
    const Vec2 curPivot = { r.x + r.width * pivot.x, r.y + r.height * pivot.y };
    const Vec2 delta    = { world.x - curPivot.x, world.y - curPivot.y };
    anchoredPosition.x += delta.x;
    anchoredPosition.y += delta.y;
}

void RectTransform::SetRotation(Math::Quat world) {
    Math::Quat parentRot = Math::Quat::Identity();
    if (gameObject) {
        if (auto* parent = gameObject->GetParent()) {
            if (auto* prt = parent->FindComponent<RectTransform>()) {
                parentRot = prt->rotation();
            }
        }
    }
    // Inverse-compose: local.rot = parent.rot^-1 * world.rot
    localRotation = parentRot.Conjugate() * world;
}

Vec2 RectTransform::size() const {
    const Rect r = GetRect();
    return { r.width, r.height };
}

} // namespace Fire2D::UI
