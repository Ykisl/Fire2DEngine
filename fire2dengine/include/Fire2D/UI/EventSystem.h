#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

// Глобальный диспетчер указательных событий для UI. Создаётся
// `Instantiate<EventSystem>()` в сцене; каждый кадр опрашивает
// `Input::MousePosition` и `IsMousePressed/Released`, ищет все Canvas'ы
// в сцене и через `Canvas::HitTest` определяет targetGameObject.
//
// Унифицировано с Unity uGUI EventSystem:
//   - Enter/Exit fire'ятся при смене hovered-узла.
//   - Down fires на pointerEnter target в момент нажатия.
//   - Up fires на pressTarget (где нажали), даже если курсор ушёл.
//   - Click fires только если up попало в тот же rect, что и down.
//
// Если в сцене нет EventSystem'а - UI рендерится, но ни на что не
// реагирует (как Unity без EventSystem'а).
class FIRE2D_EXPORT EventSystem : public GameObject {
public:
    EventSystem();

    void OnUpdate(float dt) override;

    // Unity-style currentSelectedGameObject. Эксклюзивный фокус - ровно
    // один Selectable в сцене может быть "selected". Устанавливается
    // автоматически по pointer click на Selectable'е (старый - deselect'ится).
    // Передавай nullptr чтобы очистить выделение.
    void        SetSelected(GameObject* go);
    GameObject* Selected() const { return m_CurrentSelected; }

private:
    // GameObject под курсором в прошлом кадре (для Enter/Exit).
    GameObject* m_LastHover    = nullptr;
    // GameObject, на котором был зафиксирован OnPointerDown (для Click /
    // позднего Up).
    GameObject* m_PressTarget  = nullptr;
    // Текущий "selected" - последний кликнутый Selectable.
    GameObject* m_CurrentSelected = nullptr;

    // Helper: пройти всем Canvas'ам в сцене (от большего sortOrder к меньшему,
    // в их пределах - позднее Instantiate'd сверху), вернуть первый hit.
    GameObject* HitTestAllCanvases(Math::Vec2 screenMouse) const;
};

} // namespace Fire2D
