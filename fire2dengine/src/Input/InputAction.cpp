#include "Fire2D/Input/InputAction.h"

#include "Fire2D/Input/InputActionMap.h"
#include "Fire2D/Input/InputPrompts.h"
#include "ControlReader.h"

#include <cmath>

namespace Fire2D::Input {

namespace {


// Значение одной привязки (одиночной или составной) за кадр.
ControlSample EvalBinding(const InputBinding& b, bool km, int slot, float pressPoint) {
    if (b.kind == BindingKind::Single) {
        ControlSample s = ReadControl(b.parts[0], km, slot, pressPoint);
        s.value *= b.scale;
        s.vector = s.vector * b.scale;
        // Одномерный аналог (ось геймпада, колесо) "нажат" по значению ПОСЛЕ
        // знака привязки: Bind(GamepadAxis::LeftY, -1) в кнопке - стик вниз, а
        // не любое отклонение (раньше down считался по модулю - стик вверх тоже
        // нажимал). Осевым действиям это не мешает: их IsDown - по |value|.
        const InputControl& c = b.parts[0];
        if (c.type == ControlType::GamepadAxis) {
            s.down = s.value >= pressPoint;
        } else if (c.type == ControlType::MouseControl && MouseControl(c.code) == MouseControl::Scroll) {
            s.down = s.value > 0.0f;
        }
        return s;
    }
    const int n = b.PartCount();
    ControlSample p[4];
    ControlSample s;
    for (int i = 0; i < n; ++i) {
        p[i] = ReadControl(b.parts[i], km, slot, pressPoint);
        s.down     |= p[i].down;
        s.pressed  |= p[i].pressed;
        s.released |= p[i].released;
        if (!s.pad) s.pad = p[i].pad;
    }
    if (b.kind == BindingKind::Axis) {
        s.value = (p[1].value - p[0].value) * b.scale;
        s.vector = { s.value, 0.0f };
    } else {
        Math::Vec2 v{ p[3].value - p[2].value, p[0].value - p[1].value };   // right-left, up-down
        const float len = v.Magnitude();
        if (len > 1.0f) v = v * (1.0f / len);                              // диагональ WASD - длина 1
        s.vector = v * b.scale;
        s.value = s.vector.Magnitude();
    }
    return s;
}

std::string JoinNames(const InputBinding& b, const Gamepad* pad) {
    switch (b.kind) {
        case BindingKind::Single:
            return ControlDisplayName(b.parts[0], pad);
        case BindingKind::Axis:
            return ControlDisplayName(b.parts[0], pad) + "/" + ControlDisplayName(b.parts[1], pad);
        case BindingKind::Vector:   // как читают WASD: вверх, влево, вниз, вправо
            return ControlDisplayName(b.parts[0], pad) + "/" + ControlDisplayName(b.parts[2], pad) + "/" +
                   ControlDisplayName(b.parts[1], pad) + "/" + ControlDisplayName(b.parts[3], pad);
    }
    return {};
}

} // namespace

InputAction::InputAction(InputActionMap& map, std::string name, ActionType type)
    : m_Map(map), m_Name(std::move(name)), m_Type(type) {}

InputAction& InputAction::Add(BindingKind kind, std::initializer_list<InputControl> parts, float scale) {
    InputBinding b;
    b.kind = kind;
    b.scale = scale;
    int i = 0;
    for (const InputControl& c : parts) {
        b.parts[i] = b.defaults[i] = c;
        ++i;
    }
    m_Bindings.push_back(b);
    return *this;
}

InputAction& InputAction::Bind(InputControl control, float scale) {
    return Add(BindingKind::Single, { control }, scale);
}

InputAction& InputAction::BindAxis(InputControl negative, InputControl positive) {
    return Add(BindingKind::Axis, { negative, positive }, 1.0f);
}

InputAction& InputAction::BindVector(InputControl up, InputControl down, InputControl left, InputControl right) {
    return Add(BindingKind::Vector, { up, down, left, right }, 1.0f);
}

bool InputAction::Update(float dt, bool keyboardMouse, int gamepadSlot, bool suppressEdges) {
    bool  anyDown = false, anyPressed = false;
    float best = -1.0f, buttonValue = 0.0f, axisValue = 0.0f;
    Math::Vec2 vector{};
    bool  active = false;
    float activeMag = -1.0f;

    for (const InputBinding& b : m_Bindings) {
        const ControlSample s = EvalBinding(b, keyboardMouse, gamepadSlot, pressPoint);
        // Кнопка - направленная (отрицательное значение = не нажата: ось в другую
        // сторону); ось и вектор - по величине в любую сторону.
        const float mag = m_Type == ActionType::Vector2 ? s.vector.Magnitude()
                        : m_Type == ActionType::Button  ? std::max(0.0f, s.value)
                                                        : std::fabs(s.value);
        anyDown     |= s.down || mag >= pressPoint;
        anyPressed  |= s.pressed;
        if (mag > best) {
            best = mag;
            axisValue = s.value;
            vector = s.vector;
        }
        buttonValue = std::max(buttonValue, std::min(mag, 1.0f));

        // Кто управлял действием: свежее нажатие важнее, затем наибольшее отклонение.
        if (s.Active() || s.pressed) {
            const float rank = s.pressed ? 2.0f + mag : mag;
            if (rank > activeMag) {
                activeMag = rank;
                m_LastScheme = b.Scheme();
                m_LastGamepad = s.pad;
                active = true;
            }
        }
    }

    switch (m_Type) {
        case ActionType::Button:  m_Value = buttonValue; m_Vector = { buttonValue, 0.0f }; break;
        case ActionType::Axis:    m_Value = axisValue;   m_Vector = { axisValue, 0.0f };   break;
        case ActionType::Vector2: m_Vector = vector;     m_Value = vector.Magnitude(); break;
    }

    const bool down = anyDown;
    const bool wasDown = m_Down;
    m_Pressed  = !wasDown && (down || anyPressed);
    m_Released = wasDown ? !down : (m_Pressed && !down);   // нажали и отпустили между кадрами
    if (suppressEdges) m_Pressed = m_Released = false;
    m_HeldTime = down ? (wasDown ? m_HeldTime + dt : 0.0f) : 0.0f;
    m_Down = down;
    return active;
}

void InputAction::Reset() {
    m_Down = m_Pressed = m_Released = false;
    m_Value = 0.0f;
    m_Vector = {};
    m_HeldTime = 0.0f;
}

int InputAction::BindingIndex(InputScheme scheme) const {
    for (size_t i = 0; i < m_Bindings.size(); ++i)
        if (m_Bindings[i].Scheme() == scheme) return int(i);
    return -1;
}

const InputBinding* InputAction::BindingFor(InputScheme scheme) const {
    const int i = BindingIndex(scheme);
    return i >= 0 ? &m_Bindings[size_t(i)] : nullptr;
}

std::string InputAction::DisplayName() const {
    return DisplayName(m_Map.CurrentScheme(), m_Map.CurrentGamepad());
}

std::string InputAction::DisplayName(InputScheme scheme, const Gamepad* pad) const {
    const InputBinding* b = BindingFor(scheme);
    return b ? JoinNames(*b, pad) : std::string();
}

} // namespace Fire2D::Input
