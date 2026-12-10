#include "Fire2D/UI/EventSystem.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Input/InputActionMap.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/UI/Button.h"
#include "Fire2D/UI/Canvas.h"
#include "Fire2D/UI/PointerHandler.h"
#include "Fire2D/UI/Selectable.h"
#include "Fire2D/UI/TextInput.h"

#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::UI {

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
    // Ссылки слабые: объект, уничтоженный с прошлого кадра, - уже nullptr (не висит).
    if (hovered != m_LastHover) {
        if (GameObject* last = m_LastHover.Get()) {
            if (auto* h = last->GetComponent<IPointerHandler>())
                h->OnPointerExit();
        }
        if (hovered) {
            if (auto* h = hovered->GetComponent<IPointerHandler>())
                h->OnPointerEnter();
        }
        m_LastHover = hovered;
    }

    if (m_PressTarget.Get() && m_PressWasTouch && !m_PressExceededTapSlop) {
        const Math::Vec2 movement = mouse - m_PressStart;
        m_PressExceededTapSlop = Math::LengthSq(movement) > touchTapSlop * touchTapSlop;
    }

    // --- Down -----------------------------------------------------------
    if (Input::IsMousePressed(Input::MouseButton::Left)) {
        m_PressTarget = hovered;
        m_PressStart = Input::detail::MousePressPosition();
        m_PressWasTouch = Input::TouchCount() > 0;
        m_PressExceededTapSlop = false;
        if (hovered) {
            if (auto* h = hovered->GetComponent<IPointerHandler>())
                h->OnPointerDown();
        }

        // Эксклюзивный фокус: новый Selectable под кликом перехватывает
        // выделение. Если кликнули в пустоту - снимаем все выделения.
        GameObject* pressed = m_PressTarget.Get();
        Selectable* newSel  = pressed ? pressed->GetComponent<Selectable>() : nullptr;
        SetSelected(newSel ? pressed : nullptr);
    }

    // --- Up / Click ----------------------------------------------------
    if (Input::IsMouseReleased(Input::MouseButton::Left)) {
        bool canceled = false;
        for (int i = 0; i < Input::TouchCount(); ++i)
            canceled = canceled || Input::GetTouch(i).phase == Input::TouchPhase::Canceled;
        const bool exceededTapSlop = m_PressExceededTapSlop ||
            Math::LengthSq(mouse - m_PressStart) > touchTapSlop * touchTapSlop;
        if (GameObject* pressed = m_PressTarget.Get()) {
            if (auto* h = pressed->GetComponent<IPointerHandler>()) {
                h->OnPointerUp();
                // Click fires только если up на том же target, что и down.
                if (hovered == pressed && !canceled &&
                    (!m_PressWasTouch || !exceededTapSlop))
                    h->OnPointerClick();
            }
        }
        m_PressTarget = nullptr;
        m_PressWasTouch = false;
        m_PressExceededTapSlop = false;
    }

    if (Input::IsMousePressed(Input::MouseButton::Right)) m_RightPressTarget = hovered;
    if (Input::IsMouseReleased(Input::MouseButton::Right)) {
        if (GameObject* pressed = m_RightPressTarget.Get()) {
            if (hovered == pressed) {
                if (auto* button = pressed->GetComponent<Button>()) button->OnPointerRightClick();
            }
        }
        m_RightPressTarget = nullptr;
    }

    UpdateNavigation(dt);
}

void EventSystem::SetSelected(GameObject* go) {
    if (m_CurrentSelected == go) return;

    if (GameObject* old = m_CurrentSelected.Get()) {
        if (auto* s = old->GetComponent<Selectable>()) {
            s->NotifySelectionChanged(false);
        }
    }
    m_CurrentSelected = go;
    if (go) {
        if (auto* s = go->GetComponent<Selectable>()) {
            s->NotifySelectionChanged(true);
        }
    }
}

Selectable* EventSystem::CurrentSelectable() const {
    GameObject* current = m_CurrentSelected.Get();
    if (!current) return nullptr;
    auto* s = current->GetComponent<Selectable>();
    return s && s->IsNavigable() ? s : nullptr;
}

bool EventSystem::IsTextEditing() const {
    const auto* selected = CurrentSelectable();
    const auto* input = selected ? dynamic_cast<const TextInput*>(selected) : nullptr;
    return input && input->IsEditing();
}

Selectable* EventSystem::FirstSelectable() const {
    if (GameObject* first = firstSelected.Get()) {
        if (auto* s = first->GetComponent<Selectable>(); s && s->IsNavigable()) return s;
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
    const auto* selected = CurrentSelectable();
    const auto* textInput = selected ? dynamic_cast<const TextInput*>(selected) : nullptr;
    if (textInput && textInput->IsEditing()) {
        m_HeldMove = MoveDirection::None;
    } else {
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
    }
    if (m_Submit->IsPressed()) Submit();
    if (m_Cancel->IsPressed()) Cancel();
}

} // namespace Fire2D::UI
