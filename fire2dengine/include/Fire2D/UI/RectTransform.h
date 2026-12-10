#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/ITransform.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Component.h"

namespace Fire2D::UI {

class Canvas; // forward

// Unity-style RectTransform для UI-элементов на Canvas. Unity-parity: полный
// 3D rotation через Quat (RectTransform в Unity наследует Transform.rotation).
// Большинство UI плоское, но vault/perspective-меню/диалоговые-3D-карточки -
// валидный кейс (Image.cpp в SpriteBatch.rotation отдаст бит-точный Z-axis
// угол через ITransform::Rotation2D()).
//
// Координаты - reference pixels Canvas'а (см. Canvas::referenceResolution),
// CanvasScaler конвертирует их в screen pixels при рендеринге.
//
// Поля:
//   anchorMin / anchorMax - нормализованные координаты (0..1) в parent rect.
//     anchors совпадают → элемент "приколочен" к точке (pinpoint).
//     anchors разные      → элемент тянется (stretched).
//   anchoredPosition - offset pivot'а элемента от anchor reference point.
//   sizeDelta - дополнительный размер сверх anchor span.
//     При pinpoint anchors = просто size элемента.
//     При stretched = extra size beyond anchor area.
//   pivot - точка вращения/привязки (0..1, normalized to rect size).
//   localRotation - Quat поворот относительно parent (Unity-parity).
//   localScale - масштаб относительно parent.
//
// Иерархия parent/child живёт на GameObject (SetParent/GetChildren).
// RectTransform ищет parent rect через GameObject::GetParent()->GetComponent<RectTransform>().
class FIRE2D_EXPORT RectTransform : public Component, public ITransform {
public:
    // Один на объект, как Transform (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = RectTransform;

    Math::Vec2  anchorMin        = { 0.5f, 0.5f };
    Math::Vec2  anchorMax        = { 0.5f, 0.5f };
    Math::Vec2  anchoredPosition = { 0.0f, 0.0f };
    Math::Vec2  sizeDelta        = { 100.0f, 30.0f };
    Math::Vec2  pivot            = { 0.5f, 0.5f };
    Math::Quat  localRotation    = Math::Quat::Identity();
    Math::Vec2  localScale       = { 1.0f, 1.0f };
    // Дополнительная сенсорная область в canvas pixels с каждой стороны.
    // Влияет только на pointer hit-test, не на layout и рендеринг.
    Math::Vec2  hitSlop          = { 0.0f, 0.0f };

    // Удобный rect в canvas-pixel пространстве: bottom-left угол + size.
    // НЕ учитывает rotation - это AABB при rotation==identity. Для rotated
    // content используй position()/rotation()/size() напрямую.
    Math::Rect GetRect() const;
    Math::Rect GetHitRect() const;

    // --- ITransform (Quat-based, Unity-parity) ---
    // position() - pivot point этого rect'а в canvas-pixel space (z=0).
    // rotation() - Quat composed по цепочке parent->this.
    // Удобные float-Z helpers (Rotation2D/eulerAngles/forward/...) даются
    // базой ITransform поверх rotation()/SetRotation(Quat).
    Math::Vec3 position() const override;
    Math::Quat rotation() const override;
    Math::Vec3 scale()    const override;
    // SetPosition: устанавливает anchored-позицию так, чтобы pivot оказался
    // в world.xy. Z игнорируется (UI 2D-overlay).
    void       SetPosition(Math::Vec3 world) override;
    void       SetRotation(Math::Quat world) override;
    Math::Vec2 size() const override;

private:
    // Rect parent'а в canvas-pixel space. Если parent - обычный GameObject
    // без RectTransform - поднимается по иерархии до Canvas; от Canvas берёт
    // referenceResolution rect. Fallback: {0,0,1920,1080}.
    Math::Rect ParentRect() const;
};

} // namespace Fire2D::UI
