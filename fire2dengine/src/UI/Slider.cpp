#include "Fire2D/UI/Slider.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Canvas.h"
#include "Fire2D/UI/RectTransform.h"

#include <cmath>

namespace Fire2D::UI {

namespace {

// Конвертируем mouse-screen в canvas-pixel space через предка-Canvas.
Math::Vec2 ScreenToCanvasViaAncestor(GameObject* go, Math::Vec2 mouseScreen) {
    if (!go) return { 0.0f, 0.0f };
    if (auto* canvas = FindCanvasInAncestors(go)) {
        return canvas->ScreenToCanvas(mouseScreen);
    }
    return { 0.0f, 0.0f };
}

bool IsHorizontal(Slider::Direction d) {
    return d == Slider::Direction::LeftToRight || d == Slider::Direction::RightToLeft;
}

bool IsReversed(Slider::Direction d) {
    return d == Slider::Direction::RightToLeft || d == Slider::Direction::TopToBottom;
}

float ClampValue(float v, float lo, float hi) {
    if (lo > hi) std::swap(lo, hi);
    return Math::Clamp(v, lo, hi);
}

} // namespace

float Slider::NormalizedValue() const {
    if (maxValue == minValue) return 0.0f;
    return (value - minValue) / (maxValue - minValue);
}

void Slider::SetNormalizedValue(float t) {
    t = Math::Clamp(t, 0.0f, 1.0f);
    float v = minValue + t * (maxValue - minValue);
    if (wholeNumbers) v = std::round(v);
    value = ClampValue(v, minValue, maxValue);
}

void Slider::OnAttach() {
    m_LastEmittedValue = value;
}

// Стрелки / крестовина вдоль слайдера двигают значение, поперёк - выделение.
bool Slider::OnMove(MoveDirection dir) {
    if (!interactable) return false;
    int sign = 0;
    if (IsHorizontal(direction)) sign = dir == MoveDirection::Right ? 1 : dir == MoveDirection::Left ? -1 : 0;
    else                         sign = dir == MoveDirection::Up    ? 1 : dir == MoveDirection::Down ? -1 : 0;
    if (sign == 0) return false;
    if (IsReversed(direction)) sign = -sign;
    const float step = navigationStep > 0.0f ? navigationStep
                     : wholeNumbers ? 1.0f : std::fabs(maxValue - minValue) * 0.1f;
    float v = value + float(sign) * step;
    if (wholeNumbers) v = std::round(v);
    value = ClampValue(v, minValue, maxValue);
    EmitIfChanged();
    return true;
}

void Slider::OnPointerDown() {
    Selectable::OnPointerDown();
    if (!interactable) return;
    m_Dragging = true;
    UpdateFromMouse();
    EmitIfChanged();
}

void Slider::OnUpdate(float /*dt*/) {
    // Component::OnUpdate. ЛКМ отпущена - заканчиваем drag.
    if (m_Dragging && !Input::IsMouseDown(Input::MouseButton::Left)) {
        m_Dragging = false;
        return;
    }
    if (m_Dragging) {
        UpdateFromMouse();
        EmitIfChanged();
    }
}

void Slider::OnLateUpdate(float /*dt*/) {
    // Позиционируем handle согласно current value. Зовётся каждый кадр,
    // чтобы handle также корректно отрисовался даже если value поменяли
    // программно извне.
    if (!handleRect || !gameObject) return;
    auto* trackRt = gameObject->GetComponent<RectTransform>();
    if (!trackRt) return;

    const float t01 = NormalizedValue();
    const float t   = IsReversed(direction) ? (1.0f - t01) : t01;

    if (IsHorizontal(direction)) {
        // Handle anchor (0, 0.5), pivot (0.5, 0.5) → anchoredPosition.x в
        // диапазоне [0, track.width], y центрирован.
        handleRect->anchorMin = { 0.0f, 0.5f };
        handleRect->anchorMax = { 0.0f, 0.5f };
        handleRect->pivot     = { 0.5f, 0.5f };
        const float w = trackRt->GetRect().width;
        handleRect->anchoredPosition = { t * w, 0.0f };
    } else {
        // Vertical: y от 0 (низ track'а) до track.height (верх).
        // Anchor (0.5, 0), pivot (0.5, 0.5).
        handleRect->anchorMin = { 0.5f, 0.0f };
        handleRect->anchorMax = { 0.5f, 0.0f };
        handleRect->pivot     = { 0.5f, 0.5f };
        const float h = trackRt->GetRect().height;
        handleRect->anchoredPosition = { 0.0f, t * h };
    }
}

void Slider::UpdateFromMouse() {
    if (!gameObject) return;
    auto* trackRt = gameObject->GetComponent<RectTransform>();
    if (!trackRt) return;

    const Math::Vec2 mouse = Input::MousePosition();
    const Math::Vec2 inCanvas = ScreenToCanvasViaAncestor(gameObject, mouse);
    const Math::Rect r = trackRt->GetRect();

    float t = 0.0f;
    if (IsHorizontal(direction)) {
        const float w = r.width;
        if (w <= 0.0f) return;
        t = (inCanvas.x - r.x) / w;
    } else {
        const float h = r.height;
        if (h <= 0.0f) return;
        t = (inCanvas.y - r.y) / h;
    }
    t = Math::Clamp(t, 0.0f, 1.0f);
    if (IsReversed(direction)) t = 1.0f - t;
    SetNormalizedValue(t);
}

void Slider::EmitIfChanged() {
    if (value == m_LastEmittedValue) return;
    m_LastEmittedValue = value;
    if (onValueChanged) onValueChanged(value);
}

} // namespace Fire2D::UI
