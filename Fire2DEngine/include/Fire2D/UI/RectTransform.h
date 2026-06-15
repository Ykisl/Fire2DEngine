#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/ITransform.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Component.h"

namespace Fire2D {

class Canvas; // forward

// Unity-style RectTransform для UI-элементов на Canvas.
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
//   localRotation - поворот в радианах относительно parent.
//   localScale - масштаб относительно parent.
//
// Иерархия parent/child живёт на GameObject (SetParent/GetChildren).
// RectTransform ищет parent rect через GameObject::GetParent()->GetComponent<RectTransform>().
class FIRE2D_EXPORT RectTransform : public Component, public ITransform {
public:
    Math::Vec2  anchorMin        = { 0.5f, 0.5f };
    Math::Vec2  anchorMax        = { 0.5f, 0.5f };
    Math::Vec2  anchoredPosition = { 0.0f, 0.0f };
    Math::Vec2  sizeDelta        = { 100.0f, 30.0f };
    Math::Vec2  pivot            = { 0.5f, 0.5f };
    float       localRotation    = 0.0f;
    Math::Vec2  localScale       = { 1.0f, 1.0f };

    // Удобный rect в canvas-pixel пространстве: bottom-left угол + size.
    // НЕ учитывает rotation - это AABB при rotation==0. Для rotated content
    // используй position()/rotation()/size() напрямую.
    Math::Rect GetRect() const;

    // --- ITransform ---
    // position() - pivot point этого rect'а в canvas-pixel space (z=0).
    Math::Vec3 position() const override;
    float      rotation() const override;
    Math::Vec3 scale()    const override;
    // SetPosition: устанавливает anchored-позицию так, чтобы pivot оказался
    // в world.xy. Z игнорируется (UI 2D-overlay).
    void       SetPosition(Math::Vec3 world) override;
    void       SetRotation(float world) override;
    Math::Vec2 size() const override;

private:
    // Rect parent'а в canvas-pixel space. Если parent - обычный GameObject
    // без RectTransform - поднимается по иерархии до Canvas; от Canvas берёт
    // referenceResolution rect. Fallback: {0,0,1920,1080}.
    Math::Rect ParentRect() const;
};

} // namespace Fire2D
