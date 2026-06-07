#include "Fire2D/UI/EventSystem.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/UI/Canvas.h"
#include "Fire2D/UI/PointerHandler.h"

#include <algorithm>

namespace Fire2D {

EventSystem::EventSystem() {
    name = "EventSystem";
}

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

void EventSystem::OnUpdate(float /*dt*/) {
    const Math::Vec2 mouse = Input::MousePosition();
    GameObject* hovered = HitTestAllCanvases(mouse);

    // --- Enter / Exit ---------------------------------------------------
    if (hovered != m_LastHover) {
        if (m_LastHover && m_LastHover->IsAlive()) {
            if (auto* h = m_LastHover->FindComponent<IPointerHandler>())
                h->OnPointerExit();
        }
        if (hovered) {
            if (auto* h = hovered->FindComponent<IPointerHandler>())
                h->OnPointerEnter();
        }
        m_LastHover = hovered;
    }

    // --- Down (только ЛКМ для MVP) -------------------------------------
    if (Input::IsMousePressed(Input::MouseButton::Left)) {
        m_PressTarget = hovered;
        if (m_PressTarget) {
            if (auto* h = m_PressTarget->FindComponent<IPointerHandler>())
                h->OnPointerDown();
        }
    }

    // --- Up / Click ----------------------------------------------------
    if (Input::IsMouseReleased(Input::MouseButton::Left)) {
        if (m_PressTarget && m_PressTarget->IsAlive()) {
            if (auto* h = m_PressTarget->FindComponent<IPointerHandler>()) {
                h->OnPointerUp();
                // Click fires только если up на том же target, что и down.
                if (hovered == m_PressTarget) h->OnPointerClick();
            }
        }
        m_PressTarget = nullptr;
    }

    // Безопасность от висящих указателей на удалённые объекты.
    if (m_LastHover && !m_LastHover->IsAlive())   m_LastHover   = nullptr;
    if (m_PressTarget && !m_PressTarget->IsAlive()) m_PressTarget = nullptr;
}

} // namespace Fire2D
