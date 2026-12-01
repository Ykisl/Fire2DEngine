#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Selectable.h"

#include <cstdint>
#include <functional>

namespace Fire2D::UI {

class RectTransform;

// Unity-style Slider. Selectable + value/min/max + handle Graphic.
//
// При нажатии на track значение прыгает на mouse position. Пока кнопка
// удерживается - drag обновляет value (через Component::OnUpdate +
// Input::MousePosition). handleRect - child RectTransform, его
// anchoredPosition.x/y ставится по value автоматом.
//
// Использование:
//   auto* sliderGo = Instantiate<GameObject>();
//   sliderGo->SetParent(canvas);
//   sliderGo->AddComponent<RectTransform>()->sizeDelta = { 200, 20 };
//   sliderGo->AddComponent<Image>();      // track-фон
//   auto* slider = sliderGo->AddComponent<Slider>();
//   slider->minValue = 0; slider->maxValue = 100; slider->value = 50;
//   slider->handleRect = handleChildRT;   // дочерний rect, размер ~20×24
//   slider->onValueChanged = [](float v) { ... };
class FIRE2D_EXPORT Slider : public Selectable {
public:
    enum class Direction : uint8_t {
        LeftToRight,  // value растёт вправо
        RightToLeft,
        BottomToTop,  // value растёт вверх
        TopToBottom,
    };

    Direction      direction = Direction::LeftToRight;
    float          minValue  = 0.0f;
    float          maxValue  = 1.0f;
    float          value     = 0.0f;
    bool           wholeNumbers = false; // округлять до int
    // Шаг при навигации стрелками / крестовиной вдоль слайдера; 0 - 1/10
    // диапазона (1 при wholeNumbers).
    float          navigationStep = 0.0f;

    RectTransform* handleRect = nullptr; // child RT, его anchoredPosition меняем

    std::function<void(float)> onValueChanged;

    // 0..1 нормализованное (для удобства scrollbar'ов и т.п.).
    float NormalizedValue() const;
    void  SetNormalizedValue(float t);

    void OnPointerDown() override;
    bool OnMove(MoveDirection dir) override;
    void OnUpdate(float dt) override;
    void OnLateUpdate(float dt) override; // обновляет позицию handle'а
    void OnAttach() override;

private:
    bool m_Dragging = false;
    float m_LastEmittedValue = 0.0f;

    void UpdateFromMouse();
    void EmitIfChanged();
};

} // namespace Fire2D::UI
