#include "Fire2D/Input/InputRebind.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Input/InputActionMap.h"
#include "ActionRegistry.h"

#include <cmath>

namespace Fire2D::Input {

namespace {

constexpr float kAnalogOn = 0.6f;   // ось / стик засчитывается, когда переходит этот порог

enum class Want { Button, Axis, Vector };


// Аналоговые величины слота: |левый стик|, |правый стик|, левый и правый триггеры.
void Analog(Gamepad& pad, float out[4]) {
    out[0] = pad.RawLeftStick().Magnitude();
    out[1] = pad.RawRightStick().Magnitude();
    out[2] = pad.RawAxis(GamepadAxis::LeftTrigger);
    out[3] = pad.RawAxis(GamepadAxis::RightTrigger);
}

} // namespace

InputRebind::InputRebind(InputAction& action, int bindingIndex, int part)
    : scheme(InputScheme::None), m_Action(action), m_Binding(bindingIndex), m_Part(part) {
    const auto& bindings = action.Bindings();
    if (bindingIndex < 0 || bindingIndex >= int(bindings.size()) ||
        part < 0 || part >= bindings[size_t(bindingIndex)].PartCount()) {
        m_Waiting = false;      // нечего переназначать
        return;
    }
    scheme = bindings[size_t(bindingIndex)].Scheme();
    for (int i = 0; i < kMaxGamepads; ++i) {
        Gamepad* pad = GetGamepad(i);
        if (pad->IsConnected()) Analog(*pad, m_StickBaseline[i]);
    }
    RegisterRebind(this);
}

InputRebind::~InputRebind() {
    UnregisterRebind(this);
}

void InputRebind::Cancel() {
    if (!m_Waiting) return;
    m_Waiting = false;
    if (onCancel) onCancel();      // последним: колбэк может удалить этот объект
}

void InputRebind::Update() {
    if (!m_Waiting) return;
    if (cancelKey != Key::Unknown && IsKeyPressed(cancelKey)) {
        Cancel();
        return;
    }
    InputControl c;
    if (!Capture(c)) return;
    m_Action.Bindings()[size_t(m_Binding)].parts[m_Part] = c;
    m_Waiting = false;
    if (onComplete) onComplete(c);  // последним: колбэк может удалить этот объект
}

bool InputRebind::Capture(InputControl& out) {
    const InputBinding& b = m_Action.Bindings()[size_t(m_Binding)];
    const Want want = (b.kind != BindingKind::Single || m_Action.Type() == ActionType::Button) ? Want::Button
                    : m_Action.Type() == ActionType::Axis ? Want::Axis : Want::Vector;

    if (scheme == InputScheme::KeyboardMouse) {
        if (want != Want::Button) return false;           // вектор/ось с клавиатуры - только составной привязкой
        for (int k = 0; k < int(Key::Count); ++k) {
            if (Key(k) != cancelKey && IsKeyPressed(Key(k))) { out = Key(k); return true; }
        }
        for (int m = 0; m <= int(MouseButton::X2); ++m) {
            if (IsMousePressed(MouseButton(m))) { out = MouseButton(m); return true; }
        }
        return false;
    }
    if (scheme != InputScheme::Gamepad) return false;

    const int slot = m_Action.Map().gamepadSlot;
    if (slot == kNoGamepad) return false;
    bool found = false;
    for (int i = 0; i < kMaxGamepads && !found; ++i) {
        if (slot >= 0 && i != slot) continue;
        Gamepad* pad = GetGamepad(i);
        if (!pad->IsConnected()) continue;
        float now[4];
        Analog(*pad, now);
        float* was = m_StickBaseline[i];
        auto crossed = [&](int k) { return now[k] >= kAnalogOn && was[k] < kAnalogOn; };

        const GamepadButton pressed = pad->AnyPressed();
        const bool isDPad = pressed == GamepadButton::DPadUp || pressed == GamepadButton::DPadDown ||
                            pressed == GamepadButton::DPadLeft || pressed == GamepadButton::DPadRight;
        const bool isTrigger = pressed == GamepadButton::LeftTrigger || pressed == GamepadButton::RightTrigger;

        if (want == Want::Button && pressed != GamepadButton::Count) {
            out = pressed; found = true;
        } else if (want == Want::Axis) {
            if (isTrigger) {
                out = pressed == GamepadButton::LeftTrigger ? GamepadAxis::LeftTrigger : GamepadAxis::RightTrigger;
                found = true;
            } else if (crossed(0) || crossed(1)) {
                const Math::Vec2 v = crossed(0) ? pad->RawLeftStick() : pad->RawRightStick();
                const bool horizontal = std::fabs(v.x) >= std::fabs(v.y);
                out = crossed(0) ? (horizontal ? GamepadAxis::LeftX : GamepadAxis::LeftY)
                                 : (horizontal ? GamepadAxis::RightX : GamepadAxis::RightY);
                found = true;
            } else if (crossed(2) || crossed(3)) {
                out = crossed(2) ? GamepadAxis::LeftTrigger : GamepadAxis::RightTrigger;
                found = true;
            } else if (pressed != GamepadButton::Count) {
                out = pressed; found = true;               // кнопка на ось: 0 / 1
            }
        } else if (want == Want::Vector) {
            if (isDPad) { out = GamepadControl::DPad; found = true; }
            else if (crossed(0)) { out = GamepadControl::LeftStick; found = true; }
            else if (crossed(1)) { out = GamepadControl::RightStick; found = true; }
        }
        for (int k = 0; k < 4; ++k) was[k] = now[k];
    }
    return found;
}

} // namespace Fire2D::Input
