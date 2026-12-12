#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Selectable.h"

#include <cstdint>
#include <functional>

namespace Fire2D::UI {

class RectTransform;

// Unity-style Scrollbar. Аналог Slider'а, но handle имеет переменный
// размер (`size` 0..1) - отражает, какую долю содержимого видно. value
// тоже 0..1 - позиция начала видимого окна.
//
// Использование:
//   auto* bar = ...->AddComponent<Scrollbar>();
//   bar->size = 0.3f;     // thumb занимает 30% track'а
//   bar->value = 0.5f;    // в середине
//   bar->onValueChanged = [](float v) { ... };
class FIRE2D_EXPORT Scrollbar : public Selectable {
public:
    enum class Direction : uint8_t {
        LeftToRight, RightToLeft, BottomToTop, TopToBottom,
    };

    Direction      direction = Direction::LeftToRight;
    float          value     = 0.0f; // 0..1
    float          navigationStep = 0.1f; // шаг стрелками / крестовиной
    float          size      = 0.2f; // 0..1, размер thumb в долях track'а

    RectTransform* handleRect = nullptr;

    std::function<void(float)> onValueChanged;

    // Synchronize the handle after external scrolling without emitting a user edit.
    void SetValueWithoutNotify(float next);

    void OnPointerDown() override;
    bool OnMove(MoveDirection dir) override;
    void OnUpdate(float dt) override;
    void OnLateUpdate(float dt) override;
    void OnAttach() override;

private:
    bool  m_Dragging          = false;
    float m_LastEmittedValue  = 0.0f;
    float m_DragGrabOffset    = 0.0f; // где в thumb схватили (0..size)

    void UpdateFromMouse(bool initialGrab);
    void EmitIfChanged();
};

} // namespace Fire2D::UI
