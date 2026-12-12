#include "Fire2D/UI/Scrollbar.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Canvas.h"
#include "Fire2D/UI/RectTransform.h"

namespace Fire2D::UI {

namespace {

bool IsHorizontal(Scrollbar::Direction d) {
    return d == Scrollbar::Direction::LeftToRight ||
           d == Scrollbar::Direction::RightToLeft;
}
bool IsReversed(Scrollbar::Direction d) {
    return d == Scrollbar::Direction::RightToLeft ||
           d == Scrollbar::Direction::TopToBottom;
}

Math::Vec2 ScreenToCanvasViaAncestor(GameObject* go, Math::Vec2 mouseScreen) {
    if (!go) return { 0.0f, 0.0f };
    if (auto* canvas = FindCanvasInAncestors(go)) {
        return canvas->ScreenToCanvas(mouseScreen);
    }
    return { 0.0f, 0.0f };
}

} // namespace

bool Scrollbar::OnMove(MoveDirection dir) {
    if (!interactable) return false;
    int sign = 0;
    if (IsHorizontal(direction)) sign = dir == MoveDirection::Right ? 1 : dir == MoveDirection::Left ? -1 : 0;
    else                         sign = dir == MoveDirection::Up    ? 1 : dir == MoveDirection::Down ? -1 : 0;
    if (sign == 0) return false;
    if (IsReversed(direction)) sign = -sign;
    value = Math::Clamp(value + float(sign) * navigationStep, 0.0f, 1.0f);
    EmitIfChanged();
    return true;
}

void Scrollbar::SetValueWithoutNotify(float next) {
    value = m_LastEmittedValue = Math::Clamp(next, 0.0f, 1.0f);
}

void Scrollbar::OnAttach() {
    m_LastEmittedValue = value;
}

void Scrollbar::OnPointerDown() {
    Selectable::OnPointerDown();
    if (!interactable) return;
    m_Dragging = true;
    UpdateFromMouse(/*initialGrab=*/true);
    EmitIfChanged();
}

void Scrollbar::OnUpdate(float /*dt*/) {
    if (m_Dragging && !Input::IsMouseDown(Input::MouseButton::Left)) {
        m_Dragging = false;
        return;
    }
    if (m_Dragging) {
        UpdateFromMouse(/*initialGrab=*/false);
        EmitIfChanged();
    }
}

void Scrollbar::OnLateUpdate(float /*dt*/) {
    if (!handleRect || !gameObject) return;
    auto* trackRt = gameObject->GetComponent<RectTransform>();
    if (!trackRt) return;

    const Math::Rect r = trackRt->GetRect();
    const float clampedSize = Math::Clamp(size, 0.0f, 1.0f);
    const float clampedValue = Math::Clamp(value, 0.0f, 1.0f);
    const float t = IsReversed(direction) ? (1.0f - clampedValue) : clampedValue;

    if (IsHorizontal(direction)) {
        // Anchor (0, 0) до (0, 1) - растягиваем по высоте track'а.
        // Pivot (0, 0.5). anchoredPosition.x = t * (W - thumbW).
        handleRect->anchorMin = { 0.0f, 0.0f };
        handleRect->anchorMax = { 0.0f, 1.0f };
        handleRect->pivot     = { 0.0f, 0.5f };
        const float thumbW = r.width * clampedSize;
        handleRect->sizeDelta        = { thumbW, 0.0f };
        handleRect->anchoredPosition = { t * (r.width - thumbW), 0.0f };
    } else {
        handleRect->anchorMin = { 0.0f, 0.0f };
        handleRect->anchorMax = { 1.0f, 0.0f };
        handleRect->pivot     = { 0.5f, 0.0f };
        const float thumbH = r.height * clampedSize;
        handleRect->sizeDelta        = { 0.0f, thumbH };
        handleRect->anchoredPosition = { 0.0f, t * (r.height - thumbH) };
    }
}

void Scrollbar::UpdateFromMouse(bool initialGrab) {
    if (!gameObject) return;
    auto* trackRt = gameObject->GetComponent<RectTransform>();
    if (!trackRt) return;

    const Math::Vec2 mouse = Input::MousePosition();
    const Math::Vec2 inCanvas = ScreenToCanvasViaAncestor(gameObject, mouse);
    const Math::Rect r = trackRt->GetRect();
    const float clampedSize = Math::Clamp(size, 0.0f, 1.0f);

    // axis: 0..1 относительно длины track'а (вычитая thumb)
    float axisLen, mouseOnTrack;
    if (IsHorizontal(direction)) {
        axisLen      = r.width;
        mouseOnTrack = inCanvas.x - r.x;
    } else {
        axisLen      = r.height;
        mouseOnTrack = inCanvas.y - r.y;
    }
    if (axisLen <= 0.0f) return;

    const float free = axisLen * (1.0f - clampedSize);
    const float thumbHalf = axisLen * clampedSize * 0.5f;

    if (initialGrab) {
        // Если кликнули внутрь thumb'а - запоминаем grab-offset, чтобы при
        // drag'е значение не "телепортировалось". Если кликнули в пустую
        // часть track'а - центрируем thumb на mouse.
        // Match the physical handle position used by OnLateUpdate.
        const float normalized = Math::Clamp(value, 0.0f, 1.0f);
        const float thumbCenter = thumbHalf + (IsReversed(direction) ? 1.0f - normalized : normalized) * free;
        const float dist = mouseOnTrack - thumbCenter;
        if (std::abs(dist) <= thumbHalf) {
            m_DragGrabOffset = dist;
            return;
        }
        m_DragGrabOffset = 0.0f;
    }

    float t = 0.0f;
    if (free > 0.0f) {
        t = (mouseOnTrack - thumbHalf - m_DragGrabOffset) / free;
    }
    t = Math::Clamp(t, 0.0f, 1.0f);
    if (IsReversed(direction)) t = 1.0f - t;
    value = t;
}

void Scrollbar::EmitIfChanged() {
    if (value == m_LastEmittedValue) return;
    m_LastEmittedValue = value;
    if (onValueChanged) onValueChanged(value);
}

} // namespace Fire2D::UI
