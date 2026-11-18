#include "ControlReader.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Input/InputActionMap.h"

#include <cmath>

namespace Fire2D::Input {

namespace {

ControlSample ButtonSample(bool down, bool pressed, bool released) {
    ControlSample s;
    s.down = down;
    s.pressed = pressed;
    s.released = released;
    s.value = down ? 1.0f : 0.0f;
    return s;
}

ControlSample VectorSample(Math::Vec2 v, float pressPoint) {
    ControlSample s;
    const float len = std::sqrt(v.x * v.x + v.y * v.y);
    if (len > 1.0f) v = v * (1.0f / len);
    s.vector = v;
    s.value = std::min(len, 1.0f);
    s.down = s.value >= pressPoint;
    return s;
}

ControlSample ReadPad(InputControl c, Gamepad& pad, float pressPoint) {
    ControlSample s;
    switch (c.type) {
        case ControlType::GamepadButton: {
            const auto b = GamepadButton(c.code);
            s = ButtonSample(pad.IsDown(b), pad.IsPressed(b), pad.IsReleased(b));
            break;
        }
        case ControlType::GamepadAxis: {
            const float v = pad.Axis(GamepadAxis(c.code));
            s.value = v;
            s.vector = { v, 0.0f };
            s.down = std::fabs(v) >= pressPoint;
            break;
        }
        case ControlType::GamepadControl:
            switch (GamepadControl(c.code)) {
                case GamepadControl::LeftStick:  s = VectorSample(pad.LeftStick(), pressPoint); break;
                case GamepadControl::RightStick: s = VectorSample(pad.RightStick(), pressPoint); break;
                case GamepadControl::DPad: {
                    s = VectorSample(pad.DPad(), pressPoint);
                    for (GamepadButton b : { GamepadButton::DPadUp, GamepadButton::DPadDown,
                                             GamepadButton::DPadLeft, GamepadButton::DPadRight }) {
                        s.pressed  |= pad.IsPressed(b);
                        s.released |= pad.IsReleased(b);
                    }
                    break;
                }
                case GamepadControl::Confirm:
                case GamepadControl::Cancel: {
                    const GamepadButton b = GamepadControl(c.code) == GamepadControl::Confirm
                                                ? pad.ConfirmButton() : pad.CancelButton();
                    s = ButtonSample(pad.IsDown(b), pad.IsPressed(b), pad.IsReleased(b));
                    break;
                }
            }
            break;
        default: break;
    }
    if (s.Active()) s.pad = &pad;
    return s;
}

} // namespace

ControlSample ReadControl(InputControl c, bool keyboardMouse, int gamepadSlot, float pressPoint) {
    switch (c.Device()) {
        case InputDeviceKind::Keyboard: {
            if (!keyboardMouse) return {};
            const Key k = Key(c.code);
            return ButtonSample(IsKeyDown(k), IsKeyPressed(k), IsKeyReleased(k));
        }
        case InputDeviceKind::Mouse: {
            if (!keyboardMouse) return {};
            if (c.type == ControlType::MouseButton) {
                const auto b = MouseButton(c.code);
                return ButtonSample(IsMouseDown(b), IsMousePressed(b), IsMouseReleased(b));
            }
            ControlSample s;
            if (MouseControl(c.code) == MouseControl::Scroll) {
                s.value = MouseWheel();
                s.vector = { 0.0f, s.value };
            } else {
                const Math::Vec2 d = MouseDelta();
                s.vector = { d.x, -d.y };                     // Y вверх, как у стиков
                s.value = std::sqrt(d.x * d.x + d.y * d.y);
            }
            s.down = s.value != 0.0f;
            return s;
        }
        case InputDeviceKind::Gamepad: {
            if (gamepadSlot == kNoGamepad) return {};
            if (gamepadSlot >= 0) {
                Gamepad* pad = GetGamepad(gamepadSlot);
                return pad->IsConnected() ? ReadPad(c, *pad, pressPoint) : ControlSample{};
            }
            // Любой геймпад: значение - у самого отклонённого, защёлки - от всех.
            ControlSample best;
            bool pressed = false, released = false;
            for (int i = 0; i < kMaxGamepads; ++i) {
                Gamepad* pad = GetGamepad(i);
                if (!pad->IsConnected()) continue;
                const ControlSample s = ReadPad(c, *pad, pressPoint);
                pressed  |= s.pressed;
                released |= s.released;
                if ((s.down && !best.down) || (s.down == best.down && std::fabs(s.value) > std::fabs(best.value)))
                    best = s;
            }
            best.pressed  = pressed;
            best.released = released;
            return best;
        }
        case InputDeviceKind::None: break;
    }
    return {};
}

} // namespace Fire2D::Input
