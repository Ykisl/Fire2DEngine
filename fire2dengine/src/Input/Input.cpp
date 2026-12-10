#include "Fire2D/Input/Input.h"

#include "GamepadManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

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
Vec2  g_MousePressPos{};
Vec2  g_MousePosPrev{};
Vec2  g_MouseDelta{};
float g_ScrollThisFrame = 0.0f;
float g_ScrollAccum     = 0.0f;
std::vector<uint32_t> g_TextInput;

std::vector<Touch> g_Touches;
int32_t            g_PrimaryTouchId = -1;
bool               g_BlockPrimaryUntilAllReleased = false;

bool IsActive(TouchPhase phase) {
    return phase != TouchPhase::Ended && phase != TouchPhase::Canceled;
}

bool HasActiveTouches() {
    for (const Touch& touch : g_Touches)
        if (IsActive(touch.phase)) return true;
    return false;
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
std::span<const uint32_t> TextInput() { return g_TextInput; }

int TouchCount() { return (int)g_Touches.size(); }

const Touch& GetTouch(int index) {
    static const Touch empty;
    if (index < 0 || index >= TouchCount()) return empty;
    return g_Touches[(size_t)index];
}

const Touch* FindTouch(int32_t id) {
    for (const Touch& touch : g_Touches)
        if (touch.id == id) return &touch;
    return nullptr;
}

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
    g_TextInput.clear();

    for (Touch& touch : g_Touches) {
        touch.deltaPosition = {};
        if (touch.phase == TouchPhase::Began || touch.phase == TouchPhase::Moved)
            touch.phase = TouchPhase::Stationary;
    }
    std::erase_if(g_Touches, [](const Touch& touch) { return !IsActive(touch.phase); });
    if (g_BlockPrimaryUntilAllReleased && !HasActiveTouches())
        g_BlockPrimaryUntilAllReleased = false;
}

void OnKey(Key key, bool down) {
    if (key == Key::Unknown) return;
    g_KeysNow[(int)key] = down;
    // Latch: однократно фиксируем press/release. Не перезапишется
    // последующим противоположным event'ом в том же кадре.
    if (down) g_KeysPressedLatch[(int)key] = true;
    else      g_KeysReleasedLatch[(int)key] = true;
}

void OnMouseButton(MouseButton button, bool down) {
    if (button < MouseButton::Left || button >= MouseButton::Count) return;
    const int index = (int)button;
    if (down) g_MousePressPos = g_MousePos;
    g_MouseNow[index] = down;
    if (down) g_MousePressedLatch[index] = true;
    else      g_MouseReleasedLatch[index] = true;
}

void OnMouseMove(double x, double y) {
    g_MousePos = { (float)x, (float)y };
}

Vec2 MousePressPosition() { return g_MousePressPos; }

void OnTouch(int32_t id, double x, double y, TouchPhase phase) {
    if (id < 0) return;
    const Vec2 position = { (float)x, (float)y };
    auto it = std::find_if(g_Touches.begin(), g_Touches.end(),
                           [id](const Touch& touch) { return touch.id == id; });
    if (it == g_Touches.end()) {
        if (phase != TouchPhase::Began) return;
        Touch touch;
        touch.id = id;
        touch.position = position;
        touch.phase = TouchPhase::Began;
        g_Touches.push_back(touch);
    } else {
        it->deltaPosition = phase == TouchPhase::Moved ? position - it->position : Vec2{};
        it->position = position;
        it->phase = phase;
    }

    if (phase == TouchPhase::Began && g_PrimaryTouchId < 0 &&
        !g_BlockPrimaryUntilAllReleased) {
        g_PrimaryTouchId = id;
        OnMouseMove(x, y);
        OnMouseButton(MouseButton::Left, true);
    }

    if (id == g_PrimaryTouchId) {
        OnMouseMove(x, y);
        if (phase == TouchPhase::Ended || phase == TouchPhase::Canceled) {
            OnMouseButton(MouseButton::Left, false);
            g_PrimaryTouchId = -1;
            g_BlockPrimaryUntilAllReleased = HasActiveTouches();
        }
    }
}

void ResetTouchInput() {
    if (g_PrimaryTouchId >= 0) OnMouseButton(MouseButton::Left, false);
    for (Touch& touch : g_Touches) touch.phase = TouchPhase::Canceled;
    g_PrimaryTouchId = -1;
    g_BlockPrimaryUntilAllReleased = false;
}

void OnScroll(double /*dx*/, double dy) {
    g_ScrollAccum += (float)dy;
}

void OnChar(uint32_t codepoint) {
    if (codepoint <= 0x10FFFF && !(codepoint >= 0xD800 && codepoint <= 0xDFFF))
        g_TextInput.push_back(codepoint);
}

void InitGamepads()            { GamepadManager::Instance().Init(); }
void ShutdownGamepads()        { GamepadManager::Instance().Shutdown(); }
void UpdateGamepads(float dt)  { GamepadManager::Instance().Update(dt); }

} // namespace detail

} // namespace Fire2D::Input
