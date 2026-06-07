#include "Fire2D/UI/Selectable.h"
#include "Fire2D/UI/Image.h"

namespace Fire2D {

void Selectable::SetState(State s) {
    if (s == m_State) return;
    m_State = s;
    ApplyStateTint();
    OnStateChanged();
}

void Selectable::ApplyStateTint() {
    if (!targetGraphic) return;
    switch (m_State) {
        case State::Normal:   targetGraphic->color = normalColor;   break;
        case State::Selected: targetGraphic->color = selectedColor; break;
        case State::Hover:    targetGraphic->color = hoverColor;    break;
        case State::Pressed:  targetGraphic->color = pressedColor;  break;
        case State::Disabled: targetGraphic->color = disabledColor; break;
    }
}

static Selectable::State ResolveState(bool interactable, bool selected,
                                      bool hover, bool pressed)
{
    if (!interactable) return Selectable::State::Disabled;
    if (pressed)       return Selectable::State::Pressed;
    if (hover)         return Selectable::State::Hover;
    if (selected)      return Selectable::State::Selected;
    return Selectable::State::Normal;
}

void Selectable::OnPointerEnter() {
    if (!interactable) return;
    m_IsHover = true;
    SetState(ResolveState(interactable, m_IsSelected, m_IsHover, m_IsPressed));
}

void Selectable::OnPointerExit() {
    m_IsHover = false;
    SetState(ResolveState(interactable, m_IsSelected, m_IsHover, m_IsPressed));
}

void Selectable::OnPointerDown() {
    if (!interactable) return;
    m_IsPressed = true;
    SetState(ResolveState(interactable, m_IsSelected, m_IsHover, m_IsPressed));
}

void Selectable::OnPointerUp() {
    m_IsPressed = false;
    SetState(ResolveState(interactable, m_IsSelected, m_IsHover, m_IsPressed));
}

void Selectable::NotifySelectionChanged(bool selected) {
    if (m_IsSelected == selected) return;
    m_IsSelected = selected;
    SetState(ResolveState(interactable, m_IsSelected, m_IsHover, m_IsPressed));
    if (selected) OnSelect();
    else          OnDeselect();
}

} // namespace Fire2D
