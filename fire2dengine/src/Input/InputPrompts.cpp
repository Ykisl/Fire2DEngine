#include "Fire2D/Input/InputPrompts.h"

#include "Fire2D/Input/Gamepad.h"
#include "Fire2D/Input/GamepadDb.h"
#include "KeyTable.h"

#include <cctype>

namespace Fire2D::Input {

namespace {

constexpr const char* kMouseNames[] = { "Left Mouse", "Right Mouse", "Middle Mouse", "Mouse 4",
                                        "Mouse 5", "Mouse 6", "Mouse 7", "Mouse 8" };
constexpr const char* kMouseIcons[] = { "left", "right", "middle", "x1", "x2", "button5", "button6", "button7" };

GamepadButton ResolveConfirmCancel(InputControl c, GamepadFamily family) {
    return c.code == uint8_t(GamepadControl::Confirm) ? GamepadDb::ConfirmButton(family)
                                                       : GamepadDb::CancelButton(family);
}

const char* IconSet(GamepadFamily family) {
    switch (family) {
        case GamepadFamily::PlayStation: return "playstation";
        case GamepadFamily::Nintendo:    return "nintendo";
        default:                         return "xbox";
    }
}

// "D-Pad Up" -> "dpad_up", "Left Paddle" -> "left_paddle", "-" -> "minus".
std::string IconToken(std::string name) {
    if (name == "-") return "minus";
    if (name == "+") return "plus";
    std::string out;
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (c == '-') continue;
        out += c == ' ' ? '_' : char(std::tolower((unsigned char)c));
    }
    return out;
}

std::string Lower(const char* s) {
    std::string out(s);
    for (char& c : out) c = char(std::tolower((unsigned char)c));
    return out;
}

} // namespace

const char* KeyName(Key key) {
    if (key == Key::Unknown || key >= Key::Count) return "";
    return kKeyNames[int(key)].display;
}

std::string ControlDisplayName(InputControl c, const Gamepad* pad) {
    if (pad && pad->IsConnected()) return ControlDisplayName(c, pad->Family(), pad->Model());
    return ControlDisplayName(c, GamepadFamily::Unknown);
}

std::string ControlDisplayName(InputControl c, GamepadFamily family, GamepadModel model) {
    switch (c.type) {
        case ControlType::Key:
            return KeyName(Key(c.code));
        case ControlType::MouseButton:
            return c.code < std::size(kMouseNames) ? kMouseNames[c.code] : "Mouse";
        case ControlType::MouseControl:
            return c.code == uint8_t(MouseControl::Scroll) ? "Mouse Wheel" : "Mouse";
        case ControlType::GamepadButton:
            return GamepadDb::ButtonName(family, model, GamepadButton(c.code));
        case ControlType::GamepadAxis:
            switch (GamepadAxis(c.code)) {
                case GamepadAxis::LeftX:        return "Left Stick X";
                case GamepadAxis::LeftY:        return "Left Stick Y";
                case GamepadAxis::RightX:       return "Right Stick X";
                case GamepadAxis::RightY:       return "Right Stick Y";
                case GamepadAxis::LeftTrigger:  return GamepadDb::ButtonName(family, model, GamepadButton::LeftTrigger);
                case GamepadAxis::RightTrigger: return GamepadDb::ButtonName(family, model, GamepadButton::RightTrigger);
                case GamepadAxis::Count:        break;
            }
            return "";
        case ControlType::GamepadControl:
            switch (GamepadControl(c.code)) {
                case GamepadControl::LeftStick:  return "Left Stick";
                case GamepadControl::RightStick: return "Right Stick";
                case GamepadControl::DPad:       return "D-Pad";
                case GamepadControl::Confirm:
                case GamepadControl::Cancel:
                    return GamepadDb::ButtonName(family, model, ResolveConfirmCancel(c, family));
            }
            return "";
        case ControlType::None: break;
    }
    return "";
}

std::string ControlIconId(InputControl c, GamepadFamily family, GamepadModel model) {
    const std::string set = std::string(IconSet(family)) + "/";
    switch (c.type) {
        case ControlType::Key:
            if (c.code < size_t(Key::Count)) return "keyboard/" + Lower(kKeyNames[c.code].id);
            return "";
        case ControlType::MouseButton:
            return c.code < std::size(kMouseIcons) ? std::string("mouse/") + kMouseIcons[c.code] : "";
        case ControlType::MouseControl:
            return c.code == uint8_t(MouseControl::Scroll) ? "mouse/scroll" : "mouse/delta";
        case ControlType::GamepadButton:
            return set + IconToken(GamepadDb::ButtonName(family, model, GamepadButton(c.code)));
        case ControlType::GamepadAxis:
            switch (GamepadAxis(c.code)) {
                case GamepadAxis::LeftX: case GamepadAxis::LeftY:   return set + "left_stick";
                case GamepadAxis::RightX: case GamepadAxis::RightY: return set + "right_stick";
                case GamepadAxis::LeftTrigger:
                    return set + IconToken(GamepadDb::ButtonName(family, model, GamepadButton::LeftTrigger));
                case GamepadAxis::RightTrigger:
                    return set + IconToken(GamepadDb::ButtonName(family, model, GamepadButton::RightTrigger));
                case GamepadAxis::Count: break;
            }
            return "";
        case ControlType::GamepadControl:
            switch (GamepadControl(c.code)) {
                case GamepadControl::LeftStick:  return set + "left_stick";
                case GamepadControl::RightStick: return set + "right_stick";
                case GamepadControl::DPad:       return set + "dpad";
                case GamepadControl::Confirm:
                case GamepadControl::Cancel:
                    return set + IconToken(GamepadDb::ButtonName(family, model, ResolveConfirmCancel(c, family)));
            }
            return "";
        case ControlType::None: break;
    }
    return "";
}

} // namespace Fire2D::Input
