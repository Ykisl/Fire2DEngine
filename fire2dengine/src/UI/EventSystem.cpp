#include "Fire2D/UI/EventSystem.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Input/InputActionMap.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/UI/Canvas.h"
#include "Fire2D/UI/PointerHandler.h"
#include "Fire2D/UI/Selectable.h"

#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

EventSystem::EventSystem() {
    name = "EventSystem";
    using namespace Input;
    m_Actions  = std::make_unique<InputActionMap>("UI");
    m_Navigate = &m_Actions->AddVector2("Navigate")
                      .BindVector(Key::Up, Key::Down, Key::Left, Key::Right)
                      .Bind(GamepadControl::DPad)
                      .Bind(GamepadControl::LeftStick);
    m_Submit   = &m_Actions->AddButton("Submit").Bind(Key::Enter).Bind(GamepadControl::Confirm);
    m_Cancel   = &m_Actions->AddButton("Cancel").Bind(Key::Escape).Bind(GamepadControl::Cancel);
}

EventSystem::~EventSystem() = default;

GameObject* EventSystem::HitTestAllCanvases(Math::Vec2 mouseScreen) const {
    auto* scene = GetScene();
    if (!scene) return nullptr;

    auto canvases = scene->FindObjectsOfType<Canvas>();
    if (canvases.empty()) return nullptr;

    // Сортируем: больший sortOrder сверху (приоритет на hit). Для одинакового
    // sortOrder сохраняем порядок Instantiate (stable sort).
    std::stable_sort(canvases.begin(), canvases.end(),
        [](Canvas* a, Canvas* b) { return a->sortOrder > b->sortOrder; });

    for (auto* canvas : canvases) {
        if (!canvas->IsAlive()) continue;
        const Math::Vec2 pt = canvas->ScreenToCanvas(mouseScreen);
        if (auto* hit = canvas->HitTest(pt)) return hit;
    }
    return nullptr;
}

void EventSystem::OnUpdate(float dt) {
    const Math::Vec2 mouse = Input::MousePosition();
    GameObject* hovered = HitTestAllCanvases(mouse);

    // --- Enter / Exit ---------------------------------------------------
    if (hovered != m_LastHover) {
        if (m_LastHover && m_LastHover->IsAlive()) {
            if (auto* h = m_LastHover->GetComponent<IPointerHandler>())
                h->OnPointerExit();
        }
        if (hovered) {
            if (auto* h = hovered->GetComponent<IPointerHandler>())
                h->OnPointerEnter();
        }
        m_LastHover = hovered;
    }

    // --- Down (только ЛКМ для MVP) -------------------------------------
    if (Input::IsMousePressed(Input::MouseButton::Left)) {
        m_PressTarget = hovered;
        if (m_PressTarget) {
            if (auto* h = m_PressTarget->GetComponent<IPointerHandler>())
                h->OnPointerDown();
        }

        // Эксклюзивный фокус: новый Selectable под кликом перехватывает
        // выделение. Если кликнули в пустоту - снимаем все выделения.
        Selectable* newSel = m_PressTarget
            ? m_PressTarget->GetComponent<Selectable>()
            : nullptr;
        SetSelected(newSel ? m_PressTarget : nullptr);
    }

    // --- Up / Click ----------------------------------------------------
    if (Input::IsMouseReleased(Input::MouseButton::Left)) {
        if (m_PressTarget && m_PressTarget->IsAlive()) {
            if (auto* h = m_PressTarget->GetComponent<IPointerHandler>()) {
                h->OnPointerUp();
                // Click fires только если up на том же target, что и down.
                if (hovered == m_PressTarget) h->OnPointerClick();
            }
        }
        m_PressTarget = nullptr;
    }

    UpdateNavigation(dt);

    // Безопасность от висящих указателей на удалённые объекты.
    if (m_LastHover && !m_LastHover->IsAlive())     m_LastHover   = nullptr;
    if (m_PressTarget && !m_PressTarget->IsAlive()) m_PressTarget = nullptr;
    if (m_CurrentSelected && !m_CurrentSelected->IsAlive()) {
        m_CurrentSelected = nullptr;
    }
}

void EventSystem::SetSelected(GameObject* go) {
    if (m_CurrentSelected == go) return;

    if (m_CurrentSelected && m_CurrentSelected->IsAlive()) {
        if (auto* s = m_CurrentSelected->GetComponent<Selectable>()) {
            s->NotifySelectionChanged(false);
        }
    }
    m_CurrentSelected = go;
    if (m_CurrentSelected) {
        if (auto* s = m_CurrentSelected->GetComponent<Selectable>()) {
            s->NotifySelectionChanged(true);
        }
    }
}

Selectable* EventSystem::CurrentSelectable() const {
    if (!m_CurrentSelected || !m_CurrentSelected->IsAlive()) return nullptr;
    auto* s = m_CurrentSelected->GetComponent<Selectable>();
    return s && s->IsNavigable() ? s : nullptr;
}

Selectable* EventSystem::FirstSelectable() const {
    if (firstSelected && firstSelected->IsAlive()) {
        if (auto* s = firstSelected->GetComponent<Selectable>(); s && s->IsNavigable()) return s;
    }
    // Верхний, при равенстве - левый Selectable своей сцены.
    Selectable* best = nullptr;
    Math::Rect bestRect{};
    for (Selectable* s : Selectable::AllSelectables()) {
        if (!s->IsNavigable() || s->gameObject->GetScene() != GetScene()) continue;
        auto* rt = s->gameObject->GetComponent<RectTransform>();
        if (!rt) continue;
        const Math::Rect r = rt->GetRect();
        const float top = r.y + r.height, bestTop = bestRect.y + bestRect.height;
        if (!best || top > bestTop + 0.5f || (top > bestTop - 0.5f && r.x < bestRect.x)) {
            best = s;
            bestRect = r;
        }
    }
    return best;
}

bool EventSystem::Move(MoveDirection dir) {
    if (dir == MoveDirection::None) return false;
    Selectable* cur = CurrentSelectable();
    if (!cur) {
        Selectable* first = FirstSelectable();
        if (first) SetSelected(first->gameObject);
        return first != nullptr;
    }
    if (cur->OnMove(dir)) return true;
    if (Selectable* next = cur->FindSelectable(dir)) {
        SetSelected(next->gameObject);
        return true;
    }
    return false;
}

void EventSystem::Submit() {
    if (Selectable* cur = CurrentSelectable()) {
        cur->OnSubmit();
    } else if (Selectable* first = FirstSelectable()) {
        SetSelected(first->gameObject);          // первое нажатие только выбирает
    }
}

void EventSystem::Cancel() {
    if (Selectable* cur = CurrentSelectable()) cur->OnCancel();
    if (onCancel) onCancel();
}

void EventSystem::UpdateNavigation(float dt) {
    if (!sendNavigationEvents) return;
    const Math::Vec2 v = m_Navigate->Vector();
    MoveDirection dir = MoveDirection::None;
    if (v.Magnitude() >= m_Navigate->pressPoint) {
        dir = std::fabs(v.x) > std::fabs(v.y) ? (v.x > 0.0f ? MoveDirection::Right : MoveDirection::Left)
                                              : (v.y > 0.0f ? MoveDirection::Up : MoveDirection::Down);
    }
    if (dir == MoveDirection::None) {
        m_HeldMove = MoveDirection::None;
    } else if (dir != m_HeldMove) {
        m_HeldMove = dir;
        m_RepeatTimer = moveRepeatDelay;
        Move(dir);
    } else {
        m_RepeatTimer -= dt;
        if (m_RepeatTimer <= 0.0f) {
            m_RepeatTimer = moveRepeatRate;
            Move(dir);
        }
    }
    if (m_Submit->IsPressed()) Submit();
    if (m_Cancel->IsPressed()) Cancel();
}

} // namespace Fire2D
