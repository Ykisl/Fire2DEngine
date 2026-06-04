#include "Fire2D/Input/Input.h"

#include <GLFW/glfw3.h>
#include <array>
#include <cmath>
#include <cstring>
#include <string>

namespace Fire2D::Input {
using namespace Math;

namespace {

// --- State ---------------------------------------------------------------
std::array<bool, (size_t)Key::Count>          g_KeysNow  {};
std::array<bool, (size_t)Key::Count>          g_KeysPrev {};
// Защёлки "было нажатие/отпускание в этом кадре". Устанавливаются в callback'е,
// не перезаписываются противоположным событием. Решают проблему потери fast-tap'ов
// на низком FPS, когда press+release приходят в одном poll'е и «схлопываются» в
// итоговый now=false.
std::array<bool, (size_t)Key::Count>          g_KeysPressedLatch {};
std::array<bool, (size_t)Key::Count>          g_KeysReleasedLatch{};
std::array<bool, (size_t)MouseButton::Count>  g_MouseNow {};
std::array<bool, (size_t)MouseButton::Count>  g_MousePrev{};
std::array<bool, (size_t)MouseButton::Count>  g_MousePressedLatch {};
std::array<bool, (size_t)MouseButton::Count>  g_MouseReleasedLatch{};

Vec2  g_MousePos{};
Vec2  g_MousePosPrev{};
Vec2  g_MouseDelta{};
float g_ScrollThisFrame = 0.0f;
float g_ScrollAccum     = 0.0f;

struct PadState {
    bool        connected = false;
    std::string name;
    std::array<bool,  (size_t)GamepadButton::Count> buttonsNow {};
    std::array<bool,  (size_t)GamepadButton::Count> buttonsPrev{};
    std::array<float, (size_t)GamepadAxis::Count>   axes       {};
};
std::array<PadState, kMaxGamepads> g_Pads{};

// --- GLFW → Fire2D маппинги ----------------------------------------------

Key MapGLFWKey(int k) {
    if (k >= GLFW_KEY_A && k <= GLFW_KEY_Z)
        return (Key)((int)Key::A + (k - GLFW_KEY_A));
    if (k >= GLFW_KEY_0 && k <= GLFW_KEY_9)
        return (Key)((int)Key::Num0 + (k - GLFW_KEY_0));
    if (k >= GLFW_KEY_F1 && k <= GLFW_KEY_F12)
        return (Key)((int)Key::F1 + (k - GLFW_KEY_F1));
    switch (k) {
        case GLFW_KEY_SPACE:        return Key::Space;
        case GLFW_KEY_ENTER:        return Key::Enter;
        case GLFW_KEY_ESCAPE:       return Key::Escape;
        case GLFW_KEY_TAB:          return Key::Tab;
        case GLFW_KEY_BACKSPACE:    return Key::Backspace;
        case GLFW_KEY_DELETE:       return Key::Delete;
        case GLFW_KEY_INSERT:       return Key::Insert;
        case GLFW_KEY_HOME:         return Key::Home;
        case GLFW_KEY_END:          return Key::End;
        case GLFW_KEY_PAGE_UP:      return Key::PageUp;
        case GLFW_KEY_PAGE_DOWN:    return Key::PageDown;
        case GLFW_KEY_UP:           return Key::Up;
        case GLFW_KEY_DOWN:         return Key::Down;
        case GLFW_KEY_LEFT:         return Key::Left;
        case GLFW_KEY_RIGHT:        return Key::Right;
        case GLFW_KEY_LEFT_SHIFT:   return Key::LShift;
        case GLFW_KEY_RIGHT_SHIFT:  return Key::RShift;
        case GLFW_KEY_LEFT_CONTROL: return Key::LCtrl;
        case GLFW_KEY_RIGHT_CONTROL:return Key::RCtrl;
        case GLFW_KEY_LEFT_ALT:     return Key::LAlt;
        case GLFW_KEY_RIGHT_ALT:    return Key::RAlt;
        case GLFW_KEY_LEFT_SUPER:   return Key::LSuper;
        case GLFW_KEY_RIGHT_SUPER:  return Key::RSuper;
        case GLFW_KEY_MINUS:        return Key::Minus;
        case GLFW_KEY_EQUAL:        return Key::Equals;
        case GLFW_KEY_LEFT_BRACKET: return Key::LBracket;
        case GLFW_KEY_RIGHT_BRACKET:return Key::RBracket;
        case GLFW_KEY_BACKSLASH:    return Key::Backslash;
        case GLFW_KEY_SEMICOLON:    return Key::Semicolon;
        case GLFW_KEY_APOSTROPHE:   return Key::Apostrophe;
        case GLFW_KEY_COMMA:        return Key::Comma;
        case GLFW_KEY_PERIOD:       return Key::Period;
        case GLFW_KEY_SLASH:        return Key::Slash;
        case GLFW_KEY_GRAVE_ACCENT: return Key::GraveAccent;
    }
    return Key::Unknown;
}

// GLFW GAMEPAD_BUTTON → Fire2D GamepadButton
GamepadButton MapGLFWPadButton(int b) {
    switch (b) {
        case GLFW_GAMEPAD_BUTTON_A:            return GamepadButton::A;
        case GLFW_GAMEPAD_BUTTON_B:            return GamepadButton::B;
        case GLFW_GAMEPAD_BUTTON_X:            return GamepadButton::X;
        case GLFW_GAMEPAD_BUTTON_Y:            return GamepadButton::Y;
        case GLFW_GAMEPAD_BUTTON_LEFT_BUMPER:  return GamepadButton::LB;
        case GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER: return GamepadButton::RB;
        case GLFW_GAMEPAD_BUTTON_BACK:         return GamepadButton::Back;
        case GLFW_GAMEPAD_BUTTON_START:        return GamepadButton::Start;
        case GLFW_GAMEPAD_BUTTON_GUIDE:        return GamepadButton::Guide;
        case GLFW_GAMEPAD_BUTTON_LEFT_THUMB:   return GamepadButton::LS;
        case GLFW_GAMEPAD_BUTTON_RIGHT_THUMB:  return GamepadButton::RS;
        case GLFW_GAMEPAD_BUTTON_DPAD_UP:      return GamepadButton::DPadUp;
        case GLFW_GAMEPAD_BUTTON_DPAD_RIGHT:   return GamepadButton::DPadRight;
        case GLFW_GAMEPAD_BUTTON_DPAD_DOWN:    return GamepadButton::DPadDown;
        case GLFW_GAMEPAD_BUTTON_DPAD_LEFT:    return GamepadButton::DPadLeft;
    }
    return GamepadButton::Count; // invalid
}

inline Vec2 ApplyDeadzone(Vec2 v, float dz) {
    const float mag = std::sqrt(v.x * v.x + v.y * v.y);
    if (mag < dz) return { 0.0f, 0.0f };
    const float scale = (mag - dz) / (1.0f - dz) / mag;
    return v * scale;
}

} // namespace

// =========================================================================
// Public API
// =========================================================================

bool IsKeyDown    (Key k) { return k != Key::Unknown && g_KeysNow[(int)k]; }
bool IsKeyPressed (Key k) { return k != Key::Unknown && g_KeysPressedLatch[(int)k]; }
bool IsKeyReleased(Key k) { return k != Key::Unknown && g_KeysReleasedLatch[(int)k]; }

bool IsMouseDown    (MouseButton b) { return g_MouseNow[(int)b]; }
bool IsMousePressed (MouseButton b) { return g_MousePressedLatch[(int)b]; }
bool IsMouseReleased(MouseButton b) { return g_MouseReleasedLatch[(int)b]; }

Vec2  MousePosition() { return g_MousePos;   }
Vec2  MouseDelta()    { return g_MouseDelta; }
float MouseWheel()    { return g_ScrollThisFrame; }

bool IsGamepadConnected(int slot) {
    return slot >= 0 && slot < kMaxGamepads && g_Pads[slot].connected;
}
const char* GamepadName(int slot) {
    return IsGamepadConnected(slot) ? g_Pads[slot].name.c_str() : "";
}

bool IsGamepadButtonDown(int slot, GamepadButton b) {
    if (!IsGamepadConnected(slot) || b == GamepadButton::Count) return false;
    return g_Pads[slot].buttonsNow[(int)b];
}
bool IsGamepadButtonPressed(int slot, GamepadButton b) {
    if (!IsGamepadConnected(slot) || b == GamepadButton::Count) return false;
    return g_Pads[slot].buttonsNow[(int)b] && !g_Pads[slot].buttonsPrev[(int)b];
}
bool IsGamepadButtonReleased(int slot, GamepadButton b) {
    if (!IsGamepadConnected(slot) || b == GamepadButton::Count) return false;
    return !g_Pads[slot].buttonsNow[(int)b] && g_Pads[slot].buttonsPrev[(int)b];
}
float GetGamepadAxis(int slot, GamepadAxis a) {
    if (!IsGamepadConnected(slot)) return 0.0f;
    return g_Pads[slot].axes[(int)a];
}

Vec2 GetLeftStick(int slot, float dz) {
    if (!IsGamepadConnected(slot)) return { 0.0f, 0.0f };
    return ApplyDeadzone({ g_Pads[slot].axes[(int)GamepadAxis::LeftX],
                           g_Pads[slot].axes[(int)GamepadAxis::LeftY] }, dz);
}
Vec2 GetRightStick(int slot, float dz) {
    if (!IsGamepadConnected(slot)) return { 0.0f, 0.0f };
    return ApplyDeadzone({ g_Pads[slot].axes[(int)GamepadAxis::RightX],
                           g_Pads[slot].axes[(int)GamepadAxis::RightY] }, dz);
}
float GetLeftTrigger(int slot) {
    return GetGamepadAxis(slot, GamepadAxis::LeftTrigger);
}
float GetRightTrigger(int slot) {
    return GetGamepadAxis(slot, GamepadAxis::RightTrigger);
}

// =========================================================================
// detail (вызывается движком и колбэками)
// =========================================================================

namespace detail {

void BeginFrame() {
    g_KeysPrev  = g_KeysNow;
    g_KeysPressedLatch.fill(false);
    g_KeysReleasedLatch.fill(false);

    g_MousePrev = g_MouseNow;
    g_MousePressedLatch.fill(false);
    g_MouseReleasedLatch.fill(false);

    for (auto& p : g_Pads) p.buttonsPrev = p.buttonsNow;

    g_MouseDelta = g_MousePos - g_MousePosPrev;
    g_MousePosPrev = g_MousePos;

    g_ScrollThisFrame = g_ScrollAccum;
    g_ScrollAccum = 0.0f;
}

void OnKey(int platformKey, bool down) {
    Key k = MapGLFWKey(platformKey);
    if (k == Key::Unknown) return;
    g_KeysNow[(int)k] = down;
    // Latch: однократно фиксируем press/release. Не перезапишется
    // последующим противоположным event'ом в том же кадре.
    if (down) g_KeysPressedLatch[(int)k] = true;
    else      g_KeysReleasedLatch[(int)k] = true;
}

void OnMouseButton(int platformBtn, bool down) {
    if (platformBtn < 0 || platformBtn >= (int)MouseButton::Count) return;
    g_MouseNow[platformBtn] = down;
    if (down) g_MousePressedLatch[platformBtn] = true;
    else      g_MouseReleasedLatch[platformBtn] = true;
}

void OnMouseMove(double x, double y) {
    g_MousePos = { (float)x, (float)y };
}

void OnScroll(double /*dx*/, double dy) {
    g_ScrollAccum += (float)dy;
}

void PollGamepads() {
    for (int slot = 0; slot < kMaxGamepads; ++slot) {
        auto& p = g_Pads[slot];

        if (!glfwJoystickIsGamepad(GLFW_JOYSTICK_1 + slot)) {
            p.connected = false;
            p.buttonsNow.fill(false);
            p.axes.fill(0.0f);
            continue;
        }

        GLFWgamepadstate st{};
        if (!glfwGetGamepadState(GLFW_JOYSTICK_1 + slot, &st)) {
            p.connected = false;
            continue;
        }

        if (!p.connected) {
            const char* name = glfwGetGamepadName(GLFW_JOYSTICK_1 + slot);
            p.name = name ? name : "Gamepad";
        }
        p.connected = true;

        // Кнопки
        p.buttonsNow.fill(false);
        for (int b = 0; b < GLFW_GAMEPAD_BUTTON_LAST + 1; ++b) {
            GamepadButton mapped = MapGLFWPadButton(b);
            if (mapped != GamepadButton::Count && st.buttons[b] == GLFW_PRESS) {
                p.buttonsNow[(int)mapped] = true;
            }
        }

        // Оси. GLFW даёт Y в инверсии (вверх = -1). Конвертируем под
        // привычную математическую ориентацию (вверх = +1).
        p.axes[(int)GamepadAxis::LeftX]         =  st.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        p.axes[(int)GamepadAxis::LeftY]         = -st.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        p.axes[(int)GamepadAxis::RightX]        =  st.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        p.axes[(int)GamepadAxis::RightY]        = -st.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];
        // Триггеры: GLFW возвращает в [-1..1]; нормализуем в [0..1].
        p.axes[(int)GamepadAxis::LeftTrigger]   = (st.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER ] + 1.0f) * 0.5f;
        p.axes[(int)GamepadAxis::RightTrigger]  = (st.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] + 1.0f) * 0.5f;
    }
}

} // namespace detail

} // namespace Fire2D::Input
