#pragma once

// Чтение одного контрола за кадр с учётом устройств набора действий:
// клавиатура/мышь вкл/выкл, один слот геймпада или любой.

#include "Fire2D/Input/InputControl.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::Input {

class Gamepad;

struct ControlSample {
    bool        down = false;
    bool        pressed = false;     // защёлка: нажат с прошлого кадра (только кнопочные)
    bool        released = false;
    float       value = 0.0f;        // кнопка 0/1, ось [-1,1] / [0,1], вектор - длина
    Math::Vec2  vector{};            // у векторных; ось - (value, 0)
    Gamepad*    pad = nullptr;       // какой геймпад дал значение

    bool Active() const { return down || pressed || value != 0.0f; }
};

ControlSample ReadControl(InputControl control, bool keyboardMouse, int gamepadSlot, float pressPoint);

} // namespace Fire2D::Input
