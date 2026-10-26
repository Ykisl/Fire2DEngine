#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/Gamepad.h"
#include "Fire2D/Input/Keys.h"
#include "Fire2D/Input/MouseButton.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::Input {
using namespace Math;

inline constexpr int kMaxGamepads = 4;

// --- Клавиатура -----------------------------------------------------------
FIRE2D_EXPORT bool IsKeyDown    (Key key); // удерживается
FIRE2D_EXPORT bool IsKeyPressed (Key key); // нажата в этом кадре
FIRE2D_EXPORT bool IsKeyReleased(Key key); // отпущена в этом кадре

// --- Мышь -----------------------------------------------------------------
FIRE2D_EXPORT bool  IsMouseDown    (MouseButton b);
FIRE2D_EXPORT bool  IsMousePressed (MouseButton b);
FIRE2D_EXPORT bool  IsMouseReleased(MouseButton b);
FIRE2D_EXPORT Vec2  MousePosition();    // в пикселях окна, Y вниз
FIRE2D_EXPORT Vec2  MouseDelta();       // изменение за этот кадр
FIRE2D_EXPORT float MouseWheel();       // прокрутка за этот кадр

// --- Геймпад (0..kMaxGamepads-1) ------------------------------------------
FIRE2D_EXPORT bool         IsGamepadConnected(int slot = 0);
FIRE2D_EXPORT const char*  GamepadName(int slot = 0);

FIRE2D_EXPORT bool  IsGamepadButtonDown    (int slot, GamepadButton b);
FIRE2D_EXPORT bool  IsGamepadButtonPressed (int slot, GamepadButton b);
FIRE2D_EXPORT bool  IsGamepadButtonReleased(int slot, GamepadButton b);
FIRE2D_EXPORT float GetGamepadAxis         (int slot, GamepadAxis a);

// Удобные аксессоры для стиков/триггеров с deadzone.
FIRE2D_EXPORT Vec2  GetLeftStick  (int slot = 0, float deadzone = 0.15f);
FIRE2D_EXPORT Vec2  GetRightStick (int slot = 0, float deadzone = 0.15f);
FIRE2D_EXPORT float GetLeftTrigger(int slot = 0);
FIRE2D_EXPORT float GetRightTrigger(int slot = 0);

// --- Internal (вызываются движком) ----------------------------------------
namespace detail {
    // Снимок «предыдущего кадра»; вызывается перед OnUpdate.
    void BeginFrame();
    // Колбэки платформенного бэкенда (GLFW и т.п.):
    void OnKey         (int platformKey, bool down);
    void OnMouseButton (int platformBtn, bool down);
    void OnMouseMove   (double x, double y);
    void OnScroll      (double dx, double dy);
    // Опрос подключённых геймпадов (GLFW glfwGetGamepadState).
    void PollGamepads();
}

} // namespace Fire2D::Input
