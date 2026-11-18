#include "Fire2D/Input/InputControl.h"

#include "Fire2D/Input/GamepadDb.h"
#include "KeyTable.h"

#include <iterator>

namespace Fire2D::Input {

namespace {

constexpr const char* kMouseButtons[] = { "Left", "Right", "Middle", "X1", "X2", "Button5", "Button6", "Button7" };
constexpr const char* kMouseControls[] = { "Delta", "Scroll" };
constexpr const char* kGamepadAxes[] = { "LeftX", "LeftY", "RightX", "RightY", "LeftTrigger", "RightTrigger" };
constexpr const char* kGamepadControls[] = { "LeftStick", "RightStick", "DPad", "Confirm", "Cancel" };

static_assert(std::size(kMouseButtons) == size_t(MouseButton::Count));
static_assert(std::size(kGamepadAxes) == size_t(GamepadAxis::Count));

// Кнопки - по GamepadDb::ButtonId, кроме нажатий стиков: "LeftStick" в
// тексте - сам стик (вектор), нажатие - "LeftStickPress" (как в Unity).
const char* ButtonText(GamepadButton b) {
    if (b == GamepadButton::LeftStick)  return "LeftStickPress";
    if (b == GamepadButton::RightStick) return "RightStickPress";
    return GamepadDb::ButtonId(b);
}

template <size_t N>
bool Lookup(const char* const (&names)[N], std::string_view name, uint8_t& code) {
    for (size_t i = 0; i < N; ++i)
        if (name == names[i]) { code = uint8_t(i); return true; }
    return false;
}

} // namespace

InputDeviceKind InputControl::Device() const {
    switch (type) {
        case ControlType::Key:            return InputDeviceKind::Keyboard;
        case ControlType::MouseButton:
        case ControlType::MouseControl:   return InputDeviceKind::Mouse;
        case ControlType::GamepadButton:
        case ControlType::GamepadAxis:
        case ControlType::GamepadControl: return InputDeviceKind::Gamepad;
        case ControlType::None:           break;
    }
    return InputDeviceKind::None;
}

bool InputControl::IsButton() const {
    switch (type) {
        case ControlType::Key:
        case ControlType::MouseButton:
        case ControlType::GamepadButton:  return true;
        case ControlType::GamepadControl:
            return code == uint8_t(GamepadControl::Confirm) || code == uint8_t(GamepadControl::Cancel);
        default: return false;
    }
}

std::string InputControl::ToString() const {
    switch (type) {
        case ControlType::Key:
            if (code < size_t(Key::Count)) return std::string("Keyboard/") + kKeyNames[code].id;
            break;
        case ControlType::MouseButton:
            if (code < std::size(kMouseButtons)) return std::string("Mouse/") + kMouseButtons[code];
            break;
        case ControlType::MouseControl:
            if (code < std::size(kMouseControls)) return std::string("Mouse/") + kMouseControls[code];
            break;
        case ControlType::GamepadButton:
            if (code < uint8_t(GamepadButton::Count))
                return std::string("Gamepad/") + ButtonText(GamepadButton(code));
            break;
        case ControlType::GamepadAxis:
            if (code < std::size(kGamepadAxes)) return std::string("GamepadAxis/") + kGamepadAxes[code];
            break;
        case ControlType::GamepadControl:
            if (code < std::size(kGamepadControls)) return std::string("Gamepad/") + kGamepadControls[code];
            break;
        case ControlType::None: break;
    }
    return {};
}

bool InputControl::Parse(std::string_view text, InputControl& out) {
    const size_t slash = text.find('/');
    if (slash == std::string_view::npos) return false;
    const std::string_view device = text.substr(0, slash);
    const std::string_view name   = text.substr(slash + 1);
    InputControl c;
    if (device == "Keyboard") {
        for (size_t i = 0; i < size_t(Key::Count); ++i)
            if (name == kKeyNames[i].id) { out = InputControl(Key(i)); return true; }
        return false;
    }
    if (device == "Mouse") {
        if (Lookup(kMouseButtons, name, c.code))  { c.type = ControlType::MouseButton;  out = c; return true; }
        if (Lookup(kMouseControls, name, c.code)) { c.type = ControlType::MouseControl; out = c; return true; }
        return false;
    }
    if (device == "Gamepad") {
        for (int i = 0; i < int(GamepadButton::Count); ++i)
            if (name == ButtonText(GamepadButton(i))) { out = InputControl(GamepadButton(i)); return true; }
        if (Lookup(kGamepadControls, name, c.code)) { c.type = ControlType::GamepadControl; out = c; return true; }
        return false;
    }
    if (device == "GamepadAxis") {
        if (Lookup(kGamepadAxes, name, c.code)) { c.type = ControlType::GamepadAxis; out = c; return true; }
        return false;
    }
    return false;
}

} // namespace Fire2D::Input
