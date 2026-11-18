#include "Fire2D/Input/Input.h"

#include "GamepadManager.h"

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

Gamepad* GetGamepad(int slot)  { return GamepadManager::Instance().Get(slot); }
Gamepad* PrimaryGamepad()      { return GamepadManager::Instance().Primary(); }
int      GamepadCount()        { return GamepadManager::Instance().Count(); }

int AddGamepadConnectionListener(GamepadConnectionCallback cb) {
    return GamepadManager::Instance().AddListener(std::move(cb));
}
void RemoveGamepadConnectionListener(int id) {
    GamepadManager::Instance().RemoveListener(id);
}

Gamepad* ConnectVirtualGamepad(std::shared_ptr<IGamepadDevice> device) {
    return GamepadManager::Instance().ConnectVirtual(std::move(device));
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

void InitGamepads()            { GamepadManager::Instance().Init(); }
void ShutdownGamepads()        { GamepadManager::Instance().Shutdown(); }
void UpdateGamepads(float dt)  { GamepadManager::Instance().Update(dt); }

} // namespace detail

} // namespace Fire2D::Input
