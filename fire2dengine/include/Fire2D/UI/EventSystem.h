#pragma once

#include "Fire2D/Core/WeakRef.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Navigation.h"

#include <functional>
#include <memory>

namespace Fire2D::Input { class InputAction; class InputActionMap; }

namespace Fire2D::UI {

class Selectable;

// Глобальный диспетчер указательных событий для UI. Создаётся
// `Instantiate<EventSystem>()` в сцене; каждый кадр опрашивает
// `Input::MousePosition` и `IsMousePressed/Released`, ищет все Canvas'ы
// в сцене и через `Canvas::HitTest` определяет targetGameObject.
//
// Унифицировано с Unity uGUI EventSystem:
//   - Enter/Exit fire'ятся при смене hovered-узла.
//   - Down fires на pointerEnter target в момент нажатия.
//   - Up fires на pressTarget (где нажали), даже если курсор ушёл.
//   - Click fires только если up попало на тот же target, что и down.
//
// Навигация с геймпада и клавиатуры (Unity StandaloneInputModule): набор
// действий "UI" - Navigate (стрелки, крестовина, левый стик), Submit (Enter,
// Confirm), Cancel (Escape, Cancel). Первое движение выбирает firstSelected
// (иначе верхний левый Selectable); дальше - сосед по направлению
// (Selectable::navigation), удержание повторяет шаг. Submit - OnSubmit
// выбранного (Button: onClick, Toggle: переключить), Cancel - OnCancel +
// onCancel. Привязки можно поменять: Actions().Find("Submit")->Bind(Key::Space).
//
// Если в сцене нет EventSystem'а - UI рендерится, но ни на что не
// реагирует (как Unity без EventSystem'а).
class FIRE2D_EXPORT EventSystem : public GameObject {
public:
    EventSystem();
    ~EventSystem() override;

    void OnUpdate(float dt) override;

    // --- Навигация ------------------------------------------------------------
    WeakRef<GameObject> firstSelected;              // выбирается первым движением (пусто после Destroy)
    bool        sendNavigationEvents = true;
    float       moveRepeatDelay      = 0.4f;      // удержание: первый повтор через, сек
    float       moveRepeatRate       = 0.1f;      // дальше - каждые, сек
    // Screen pixels: движение primary touch дальше порога - уже не tap/click.
    // На физическую мышь не влияет. Slider/Scrollbar drag от этого не зависит.
    float       touchTapSlop         = 12.0f;
    std::function<void()> onCancel;                // "назад" (после OnCancel выбранного)

    Input::InputActionMap& Actions() { return *m_Actions; }

    // То же, что ввод, программно: true - выделение сдвинулось или шаг съеден.
    bool Move(MoveDirection dir);
    void Submit();
    void Cancel();

    // Unity-style currentSelectedGameObject. Эксклюзивный фокус - ровно
    // один Selectable в сцене может быть "selected". Устанавливается
    // автоматически по pointer click на Selectable'е (старый - deselect'ится).
    // Передавай nullptr чтобы очистить выделение.
    void        SetSelected(GameObject* go);
    GameObject* Selected() const { return m_CurrentSelected.Get(); }
    bool IsTextEditing() const;

private:
    // Слабые ссылки: объект могут уничтожить между кадрами - голый указатель висел бы.
    // GameObject под курсором в прошлом кадре (для Enter/Exit).
    WeakRef<GameObject> m_LastHover;
    // GameObject, на котором был зафиксирован OnPointerDown (для Click / позднего Up).
    WeakRef<GameObject> m_PressTarget;
    WeakRef<GameObject> m_RightPressTarget;
    // Текущий "selected" - последний кликнутый Selectable.
    WeakRef<GameObject> m_CurrentSelected;
    Math::Vec2          m_PressStart{};
    bool                m_PressWasTouch = false;
    bool                m_PressExceededTapSlop = false;

    std::unique_ptr<Input::InputActionMap> m_Actions;
    Input::InputAction* m_Navigate = nullptr;
    Input::InputAction* m_Submit   = nullptr;
    Input::InputAction* m_Cancel   = nullptr;
    MoveDirection       m_HeldMove = MoveDirection::None;
    float               m_RepeatTimer = 0.0f;

    void UpdateNavigation(float dt);
    Selectable* CurrentSelectable() const;
    Selectable* FirstSelectable() const;

    // Helper: пройти всем Canvas'ам в сцене (от большего sortOrder к меньшему,
    // в их пределах - позднее Instantiate'd сверху), вернуть первый hit.
    GameObject* HitTestAllCanvases(Math::Vec2 screenMouse) const;
};

} // namespace Fire2D::UI
