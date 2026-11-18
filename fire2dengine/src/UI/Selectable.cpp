#include "Fire2D/UI/Selectable.h"
#include "Fire2D/UI/Image.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <limits>

namespace Fire2D {

namespace {

std::vector<Selectable*>& Registry() {
    static std::vector<Selectable*> s;
    return s;
}

GameObject* RootOf(GameObject* go) {
    while (go && go->GetParent()) go = go->GetParent();
    return go;
}

Math::Vec2 DirectionVector(MoveDirection dir) {
    switch (dir) {
        case MoveDirection::Left:  return { -1.0f, 0.0f };
        case MoveDirection::Right: return { 1.0f, 0.0f };
        case MoveDirection::Up:    return { 0.0f, 1.0f };     // canvas-space: Y вверх
        case MoveDirection::Down:  return { 0.0f, -1.0f };
        case MoveDirection::None:  break;
    }
    return { 0.0f, 0.0f };
}

} // namespace

Selectable::Selectable() {
    Registry().push_back(this);
}

Selectable::~Selectable() {
    auto& r = Registry();
    r.erase(std::remove(r.begin(), r.end(), this), r.end());
}

const std::vector<Selectable*>& Selectable::AllSelectables() {
    return Registry();
}

bool Selectable::IsNavigable() const {
    return gameObject && gameObject->IsAlive() && gameObject->IsActiveInHierarchy() &&
           interactable && navigation.mode != Navigation::Mode::None;
}

Selectable* Selectable::FindSelectable(MoveDirection dir) const {
    if (dir == MoveDirection::None || !gameObject) return nullptr;
    const bool horizontal = dir == MoveDirection::Left || dir == MoveDirection::Right;
    switch (navigation.mode) {
        case Navigation::Mode::None: return nullptr;
        case Navigation::Mode::Horizontal: if (!horizontal) return nullptr; break;
        case Navigation::Mode::Vertical:   if (horizontal) return nullptr; break;
        case Navigation::Mode::Explicit: {
            Selectable* t = dir == MoveDirection::Up   ? navigation.selectOnUp
                          : dir == MoveDirection::Down ? navigation.selectOnDown
                          : dir == MoveDirection::Left ? navigation.selectOnLeft : navigation.selectOnRight;
            return t && t->interactable && t->gameObject && t->gameObject->IsAlive() &&
                   t->gameObject->IsActiveInHierarchy() ? t : nullptr;
        }
        case Navigation::Mode::Automatic: break;
    }

    auto* rt = gameObject->GetComponent<RectTransform>();
    if (!rt) return nullptr;
    const Math::Rect r = rt->GetRect();
    const Math::Vec2 d = DirectionVector(dir);
    // От точки на краю своего прямоугольника в сторону движения (как Unity).
    const Math::Vec2 from = r.Center() + Math::Vec2{ d.x * r.width * 0.5f, d.y * r.height * 0.5f };
    GameObject* root = RootOf(gameObject);

    Selectable* best = nullptr;
    float bestScore = -std::numeric_limits<float>::infinity();
    for (Selectable* s : Registry()) {
        if (s == this || !s->IsNavigable() || RootOf(s->gameObject) != root) continue;
        auto* srt = s->gameObject->GetComponent<RectTransform>();
        if (!srt) continue;
        const Math::Vec2 v = srt->GetRect().Center() - from;
        const float dot = Math::Vec2::Dot(d, v);
        if (dot <= 0.0f) continue;
        // Ближе и точнее по направлению - выше: dot / |v|^2 (Unity).
        const float score = dot / std::max(v.SqrMagnitude(), 1e-6f);
        if (score > bestScore) {
            bestScore = score;
            best = s;
        }
    }
    return best;
}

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
