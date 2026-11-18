#pragma once

#include <cstdint>

namespace Fire2D::Input {

// Вид устройства конкретного контрола.
enum class InputDeviceKind : uint8_t { None, Keyboard, Mouse, Gamepad };

// Схема управления: клавиатура и мышь считаются одной схемой. По текущей схеме
// набор действий показывает подсказки ("Space" или "Cross") и выбирает,
// какую привязку переназначать.
enum class InputScheme : uint8_t { None, KeyboardMouse, Gamepad };

inline constexpr InputScheme SchemeOf(InputDeviceKind kind) {
    return kind == InputDeviceKind::Gamepad ? InputScheme::Gamepad
         : kind == InputDeviceKind::None    ? InputScheme::None
                                            : InputScheme::KeyboardMouse;
}

} // namespace Fire2D::Input
