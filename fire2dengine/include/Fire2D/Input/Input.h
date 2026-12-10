#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/Gamepad.h"
#include "Fire2D/Input/GamepadDevice.h"
#include "Fire2D/Input/Keys.h"
#include "Fire2D/Input/MouseButton.h"
#include "Fire2D/Input/Touch.h"
#include "Fire2D/Math/Vec2.h"

#include <functional>
#include <memory>
#include <span>

namespace Fire2D::Input {
using namespace Math;

inline constexpr int kMaxGamepads = 8;

// --- Клавиатура -----------------------------------------------------------
FIRE2D_EXPORT bool IsKeyDown    (Key key); // удерживается
FIRE2D_EXPORT bool IsKeyPressed (Key key); // нажата в этом кадре
FIRE2D_EXPORT bool IsKeyReleased(Key key); // отпущена в этом кадре
FIRE2D_EXPORT std::span<const uint32_t> TextInput(); // Unicode codepoints за этот кадр

// --- Мышь -----------------------------------------------------------------
FIRE2D_EXPORT bool  IsMouseDown    (MouseButton b);
FIRE2D_EXPORT bool  IsMousePressed (MouseButton b);
FIRE2D_EXPORT bool  IsMouseReleased(MouseButton b);
FIRE2D_EXPORT Vec2  MousePosition();    // в пикселях окна, Y вниз
FIRE2D_EXPORT Vec2  MouseDelta();       // изменение за этот кадр
FIRE2D_EXPORT float MouseWheel();       // прокрутка за этот кадр

// --- Сенсорный ввод -------------------------------------------------------
// На touch-устройствах primary touch также отражается в MousePosition и левой
// MouseButton. Primary закрепляется за первым пальцем до Ended/Canceled.
FIRE2D_EXPORT int          TouchCount();
FIRE2D_EXPORT const Touch& GetTouch(int index);
FIRE2D_EXPORT const Touch* FindTouch(int32_t id);

// --- Геймпады (см. Gamepad.h) ---------------------------------------------
// Слот 0..kMaxGamepads-1. НИКОГДА не nullptr: пустой слот - IsConnected() == false
// и нейтральные значения (слот вне диапазона - общий пустой объект).
FIRE2D_EXPORT Gamepad* GetGamepad(int slot);
// Последний геймпад, которым пользовались (Unity Gamepad.current); без
// геймпадов - пустой слот 0. Не nullptr.
FIRE2D_EXPORT Gamepad* PrimaryGamepad();
FIRE2D_EXPORT int      GamepadCount();          // подключённых сейчас

// Подключение / отключение (зовётся в начале кадра, до OnUpdate).
using GamepadConnectionCallback = std::function<void(Gamepad& pad, bool connected)>;
FIRE2D_EXPORT int  AddGamepadConnectionListener(GamepadConnectionCallback cb);   // id для Remove
FIRE2D_EXPORT void RemoveGamepadConnectionListener(int id);

// Своё устройство в слот (тесты, повтор записи, сетевой игрок, экранный
// джойстик). Слот освобождается, когда device->IsAlive() == false. nullptr -
// все слоты заняты.
FIRE2D_EXPORT Gamepad* ConnectVirtualGamepad(std::shared_ptr<IGamepadDevice> device);

// --- Internal (вызываются движком) ----------------------------------------
namespace detail {
    // Снимок «предыдущего кадра»; вызывается перед OnUpdate.
    FIRE2D_EXPORT void BeginFrame();
    // События платформенного бэкенда уже переведены в переносимые типы ввода.
    FIRE2D_EXPORT void OnKey         (Key key, bool down);
    FIRE2D_EXPORT void OnMouseButton (MouseButton button, bool down);
    FIRE2D_EXPORT void OnMouseMove   (double x, double y);
    FIRE2D_EXPORT Vec2  MousePressPosition();
    FIRE2D_EXPORT void OnTouch       (int32_t id, double x, double y, TouchPhase phase);
    FIRE2D_EXPORT void ResetTouchInput();
    FIRE2D_EXPORT void OnScroll      (double dx, double dy);
    FIRE2D_EXPORT void OnChar        (uint32_t codepoint);
    // Геймпады: бэкенды (HID-драйверы, XInput, GLFW) - старт/стоп с Application,
    // кадр - подключения, снимки, защёлки, таймеры вибрации. Без InitGamepads
    // (headless-тесты) работают только виртуальные устройства.
    FIRE2D_EXPORT void InitGamepads();
    FIRE2D_EXPORT void ShutdownGamepads();
    FIRE2D_EXPORT void UpdateGamepads(float dt);
    // Наборы действий и переназначения (после геймпадов, до OnUpdate).
    FIRE2D_EXPORT void UpdateActions(float dt);
}

} // namespace Fire2D::Input
