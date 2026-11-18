#pragma once

// Один контрол любого устройства: клавиша, кнопка мыши, кнопка / ось / стик
// геймпада. Неявно строится из перечислений - привязки пишутся как есть:
//
//   jump.Bind(Key::Space).Bind(GamepadButton::South);
//   move.Bind(GamepadControl::LeftStick);
//
// Текстовая форма - для сохранения переназначений: "Keyboard/Space",
// "Mouse/Left", "Gamepad/South", "Gamepad/LeftStick", "GamepadAxis/LeftX".

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/GamepadTypes.h"
#include "Fire2D/Input/InputDeviceKind.h"
#include "Fire2D/Input/Keys.h"
#include "Fire2D/Input/MouseButton.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Fire2D::Input {

// Контролы геймпада сверх отдельных кнопок и осей.
enum class GamepadControl : uint8_t {
    LeftStick, RightStick,      // вектор (deadzone применён)
    DPad,                       // крестовина вектором
    Confirm, Cancel,            // "подтвердить" / "назад" по семейству: у Nintendo - East / South
};

// Контролы мыши сверх кнопок.
enum class MouseControl : uint8_t {
    Delta,                      // смещение за кадр, пиксели, Y вверх
    Scroll,                     // колесо за кадр (вектор: (0, wheel))
};

enum class ControlType : uint8_t {
    None, Key, MouseButton, MouseControl, GamepadButton, GamepadAxis, GamepadControl,
};

struct FIRE2D_EXPORT InputControl {
    ControlType type = ControlType::None;
    uint8_t     code = 0;

    constexpr InputControl() = default;
    constexpr InputControl(Key k)            : type(k == Key::Unknown ? ControlType::None : ControlType::Key), code(uint8_t(k)) {}
    constexpr InputControl(MouseButton b)    : type(ControlType::MouseButton),    code(uint8_t(b)) {}
    constexpr InputControl(MouseControl m)   : type(ControlType::MouseControl),   code(uint8_t(m)) {}
    constexpr InputControl(GamepadButton b)  : type(ControlType::GamepadButton),  code(uint8_t(b)) {}
    constexpr InputControl(GamepadAxis a)    : type(ControlType::GamepadAxis),    code(uint8_t(a)) {}
    constexpr InputControl(GamepadControl c) : type(ControlType::GamepadControl), code(uint8_t(c)) {}

    bool IsValid() const { return type != ControlType::None; }
    InputDeviceKind Device() const;
    // Кнопочный: клавиша, кнопка мыши / геймпада, Confirm / Cancel (есть
    // защёлки нажатия). Остальное - аналоговые оси и векторы.
    bool IsButton() const;

    bool operator==(const InputControl&) const = default;

    std::string ToString() const;
    static bool Parse(std::string_view text, InputControl& out);
};

} // namespace Fire2D::Input
